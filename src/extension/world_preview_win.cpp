#include "system_state.hpp"
#include "game_module.hpp"
#include "serialization.hpp"
#include "opengl_wrapper.hpp"
#include "Windowsx.h"
#include <psapi.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace map {
GLuint load_province_map(std::vector<uint16_t>&, uint32_t, uint32_t);
}

namespace extension {
namespace {
constexpr uint32_t rgb(unsigned r, unsigned g, unsigned b) {
	return r | (g << 8) | (b << 16) | 0xff000000u;
}
constexpr auto ocean = rgb(44, 83, 113);
constexpr auto background = rgb(27, 34, 42);
constexpr auto start = sys::year_month_day{1444, 11, 11};
constexpr auto end = sys::year_month_day{1445, 1, 1};
struct preview_data {
	std::vector<uint32_t> colors{background};
	std::vector<std::wstring> info{L"No province selected"};
	std::vector<uint8_t> save;
	bool synthetic = true;
};

bool load_fixture(sys::state& state, void* context) {
	auto& data = *static_cast<preview_data*>(context);
	auto& raster = state.map_state.map_data;
	raster.size_x = 129;
	raster.size_y = 61;
	const auto red = state.world.create_nation();
	const auto green = state.world.create_nation();
	state.world.nation_set_color(red, rgb(211, 83, 69));
	state.world.nation_set_color(green, rgb(68, 178, 127));
	for(auto n : {red, green}) state.world.nation_set_diplomatic_points(n, 3.f);
	for(unsigned i = 0; i < 6; ++i) {
		const auto p = state.world.create_province();
		const auto owner = i % 2 == 0 ? red : green;
		if(i != 5) state.world.force_create_province_ownership(p, owner);
		data.colors.push_back(i == 5 ? ocean : state.world.nation_get_color(owner));
		data.info.push_back(L"Synthetic province " + std::to_wstring(i + 1) +
			(i == 5 ? L" | water" : i % 2 == 0 ? L" | Ember" : L" | Cedar"));
	}
	state.province_definitions.first_sea_province = province::from_map_id(6);
	raster.province_id_map.resize(size_t(raster.size_x) * raster.size_y);
	for(unsigned y = 0; y < raster.size_y; ++y)
		for(unsigned x = 0; x < raster.size_x; ++x)
			raster.province_id_map[size_t(y) * raster.size_x + x] =
				uint16_t(1 + x * 3 / raster.size_x + (y * 2 / raster.size_y) * 3);
	return true;
}

constexpr char fragment[] = R"GLSL(
in vec2 tex_coord;
out vec4 frag_color;
uniform sampler2D province_raster;
uniform sampler2D political_palette;
uniform int selected;
int read_id(ivec2 p, ivec2 size) {
	p.x = (p.x + size.x) % size.x;
	p.y = clamp(p.y, 0, size.y - 1);
	ivec2 id_bytes = ivec2(round(texelFetch(province_raster, p, 0).rg * 255.0));
	return id_bytes.x + 256 * id_bytes.y;
}
void main() {
	ivec2 size = textureSize(province_raster, 0);
	ivec2 p = clamp(ivec2(vec2(tex_coord.x, 1.0 - tex_coord.y) * vec2(size)), ivec2(0), size - 1);
	int id = read_id(p, size);
	vec4 fill = texelFetch(political_palette, ivec2(id % 256, id / 256), 0);
	if (id != read_id(p + ivec2(1, 0), size) || id != read_id(p + ivec2(0, 1), size))
		fill.rgb *= 0.64;
	if (id != 0 && id == selected)
		fill.rgb = mix(fill.rgb, vec3(1.0), 0.36);
	frag_color = fill;
}
)GLSL";

constexpr int panel_height = 72;

struct preview {
	sys::state& state;
	preview_data& data;
	HWND hwnd = nullptr, panel = nullptr;
	GLuint program = 0, palette = 0, elements = 0;
	int width = 1100, height = 590;
	bool exit = false, dragging = false;
	POINT last{};
	uint16_t selected = 0;

	~preview() {
		if(hwnd && state.open_gl.context) {
			auto& raster = state.map_state.map_data;
			glUseProgram(0);
			glDeleteProgram(program);
			glDeleteTextures(1, &palette);
			glDeleteBuffers(1, &elements);
			glDeleteTextures(1, &raster.textures[0]);
			raster.textures[0] = 0;
			glDeleteVertexArrays(map::display_data::vo_count, raster.vao_array);
			glDeleteBuffers(map::display_data::vo_count, raster.vbo_array);
			std::fill_n(raster.vao_array, map::display_data::vo_count, 0);
			std::fill_n(raster.vbo_array, map::display_data::vo_count, 0);
			ogl::shutdown_opengl(state);
		}
		if(hwnd) {
			ReleaseDC(hwnd, state.win_ptr->opengl_window_dc);
			DestroyWindow(hwnd);
		}
		state.win_ptr.reset();
	}

	void update_label() const {
		const auto date = state.current_date.to_ymd(state.start_date);
		const auto pad = [](unsigned v) { return (v < 10 ? L"0" : L"") + std::to_wstring(v); };
		auto text = std::to_wstring(date.year) + L"-" + pad(date.month) + L"-" + pad(date.day) +
			L"  |  " + data.info.at(selected) +
			L"\r\nClick to select | Middle drag / arrows: pan | Wheel: zoom | Home: fit";
		text += data.synthetic ? L" | Space: advance day | S/L: save/load in memory" : L" | Historical snapshot paused";
		SetWindowTextW(panel, text.c_str());
	}

	void fit() {
		auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		camera.pos = {0.5f, 0.5f};
		camera.zoom = 0.96f * std::min(1.f, float(width) * raster.size_y / (float(height) * raster.size_x));
	}
	void pan(float dx, float dy) {
		auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		camera.pos.x = glm::mod(camera.pos.x + dx * raster.size_y / (raster.size_x * camera.zoom), 1.f);
		camera.pos.y = std::clamp(camera.pos.y + dy / camera.zoom, 0.f, 1.f);
	}
	void zoom(float multiplier) {
		auto& value = state.map_state.zoom;
		value = std::clamp(value * multiplier, 0.08f, 45.f);
	}
	uint16_t pick(int x, int y) {
		if(x < 0 || x >= width || y < 0 || y >= height) return 0;
		auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		glm::vec2 uv{};
		camera.screen_to_map({float(x) + 0.5f, float(y) + 0.5f}, {float(width), float(height)}, map::map_view::flat, uv);
		if(uv.y < 0.f || uv.y >= 1.f) return 0;
		const auto px = std::min(unsigned(glm::mod(uv.x, 1.f) * raster.size_x), raster.size_x - 1);
		const auto py = std::min(unsigned(uv.y * raster.size_y), raster.size_y - 1);
		return raster.province_id_map[size_t(py) * raster.size_x + px];
	}
	void select(int x, int y) {
		selected = pick(x, y);
		state.map_state.set_selected_province(province::from_map_id(selected));
		update_label();
	}
	void remember() {
		data.save.resize(sys::sizeof_save_section(state));
		sys::write_save_section(data.save.data(), state);
	}
	void restore() {
		if(!data.save.empty()) sys::read_save_section(data.save.data(), data.save.data() + data.save.size(), state);
		update_label();
	}

	void initialize() {
		ogl::create_opengl_context(state);
		if(!state.open_gl.context || !GLEW_VERSION_4_3)
			throw std::runtime_error("World preview requires OpenGL 4.3");
		while(glGetError() != GL_NO_ERROR) {}
		auto root = simple_fs::get_root(state.common_fs);
		auto shader = simple_fs::open_file(root, NATIVE("assets/shaders/glsl/map_v.glsl"));
		if(!shader) throw std::runtime_error("Missing Alice assets/shaders/glsl/map_v.glsl");
		const auto code = simple_fs::view_contents(*shader);
		program = ogl::create_program(std::string_view(code.data, code.file_size), fragment);
		auto& raster = state.map_state.map_data;
		glGenVertexArrays(map::display_data::vo_count, raster.vao_array);
		glGenBuffers(map::display_data::vo_count, raster.vbo_array);
		raster.create_meshes();
		glBindVertexArray(raster.vao_array[map::display_data::vo_land]);
		glGenBuffers(1, &elements);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, elements);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, raster.map_indices.size() * sizeof(uint16_t), raster.map_indices.data(), GL_STATIC_DRAW);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		raster.textures[0] = map::load_province_map(raster.province_id_map, raster.size_x, raster.size_y);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenTextures(1, &palette);
		glBindTexture(GL_TEXTURE_2D, palette);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256);
		ogl::set_gltex_parameters(palette, GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
		raster.gen_prov_color_texture(palette, data.colors);
		if(glGetError() != GL_NO_ERROR) throw std::runtime_error("Preview mesh or texture upload failed");
	}
	void draw() {
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		glViewport(0, panel_height, width, height);
		glClearColor(0.055f, 0.075f, 0.105f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glUseProgram(program);
		glUniform1f(glGetUniformLocation(program, "aspect_ratio"), float(width) / height);
		glUniform1f(glGetUniformLocation(program, "zoom"), camera.zoom);
		glUniform2f(glGetUniformLocation(program, "map_size"), float(raster.size_x), float(raster.size_y));
		glUniform1ui(glGetUniformLocation(program, "subroutines_index"), unsigned(map::map_view::flat));
		glUniform1i(glGetUniformLocation(program, "external_flat"), 1);
		glUniform1i(glGetUniformLocation(program, "selected"), selected);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, raster.textures[0]);
		glUniform1i(glGetUniformLocation(program, "province_raster"), 0);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, palette);
		glUniform1i(glGetUniformLocation(program, "political_palette"), 1);
		glBindVertexArray(raster.vao_array[map::display_data::vo_land]);
		glEnable(GL_PRIMITIVE_RESTART);
		glPrimitiveRestartIndex(UINT16_MAX);
		// Render adjacent copies to wrap without stretching triangles over the flat-map seam.
		for(int copy = -1; copy <= 1; ++copy) {
			glUniform2f(glGetUniformLocation(program, "offset"), camera.pos.x - .5f + float(copy), camera.pos.y - .5f);
			glDrawElements(GL_TRIANGLE_STRIP, GLsizei(raster.map_indices.size() - 1), GL_UNSIGNED_SHORT, nullptr);
		}
		glDisable(GL_PRIMITIVE_RESTART);
	}
	POINT screen(float x, float y) const {
		const auto& camera = state.map_state;
		const auto& raster = camera.map_data;
		const float dx = glm::mod(x - camera.pos.x + .5f, 1.f) - .5f;
		return {LONG(width * .5f + dx * height * camera.zoom * (float(raster.size_x) / raster.size_y)),
			LONG(height * .5f + (y - camera.pos.y) * height * camera.zoom)};
	}
	void check(float x, float y, uint16_t expected) {
		const auto p = screen(x, y);
		if(pick(p.x, p.y) != expected) throw std::runtime_error("CPU map selection mismatch");
		std::array<unsigned char, 4> rgba{};
		glReadPixels(p.x, panel_height + height - 1 - p.y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
		if(rgb(rgba[0], rgba[1], rgba[2]) != data.colors.at(expected))
			throw std::runtime_error("GPU political color mismatch for province " + std::to_string(expected));
	}
	void capture(std::filesystem::path const& path) {
		const auto stride = (width * 3 + 3) & ~3;
		std::vector<unsigned char> pixels(size_t(stride) * height);
		glReadPixels(0, panel_height, width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
		BITMAPFILEHEADER file{};
		BITMAPINFOHEADER bitmap{};
		file.bfType = 0x4d42;
		file.bfOffBits = sizeof(file) + sizeof(bitmap);
		file.bfSize = file.bfOffBits + DWORD(pixels.size());
		bitmap.biSize = sizeof(bitmap);
		bitmap.biWidth = width;
		bitmap.biHeight = height;
		bitmap.biPlanes = 1;
		bitmap.biBitCount = 24;
		std::ofstream out(path, std::ios::binary);
		out.write(reinterpret_cast<char const*>(&file), sizeof(file));
		out.write(reinterpret_cast<char const*>(&bitmap), sizeof(bitmap));
		out.write(reinterpret_cast<char const*>(pixels.data()), pixels.size());
		if(!out || glGetError() != GL_NO_ERROR) throw std::runtime_error("Frame capture failed");
	}
};

LRESULT CALLBACK preview_proc(HWND hwnd, UINT message, WPARAM key, LPARAM value) {
	if(message == WM_NCCREATE) {
		auto const* create = reinterpret_cast<CREATESTRUCTW*>(value);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
	}
	auto* view = reinterpret_cast<preview*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
	if(!view) return DefWindowProcW(hwnd, message, key, value);
	const int x = GET_X_LPARAM(value), y = GET_Y_LPARAM(value);
	switch(message) {
	case WM_SIZE:
		view->width = std::max(1, int(LOWORD(value)));
		view->height = std::max(1, int(HIWORD(value)) - panel_height);
		if(view->panel) MoveWindow(view->panel, 8, view->height + 4, std::max(1, view->width - 16), panel_height - 8, TRUE);
		return 0;
	case WM_CLOSE: view->exit = true; return 0;
	case WM_LBUTTONUP: view->select(x, y); return 0;
	case WM_MBUTTONDOWN:
		view->dragging = true; view->last = {x, y}; SetCapture(hwnd); return 0;
	case WM_MBUTTONUP:
	case WM_CAPTURECHANGED:
		view->dragging = false;
		if(message == WM_MBUTTONUP) ReleaseCapture();
		return 0;
	case WM_MOUSEMOVE:
		if(view->dragging) {
			view->pan(float(view->last.x - x) / view->height, float(view->last.y - y) / view->height);
			view->last = {x, y};
		}
		return 0;
	case WM_MOUSEWHEEL:
		view->zoom(std::pow(1.18f, float(GET_WHEEL_DELTA_WPARAM(key)) / WHEEL_DELTA));
		return 0;
	case WM_KEYDOWN:
		switch(key) {
		case VK_ESCAPE: view->exit = true; break;
		case VK_HOME: view->fit(); break;
		case VK_LEFT: view->pan(-.05f, 0); break;
		case VK_RIGHT: view->pan(.05f, 0); break;
		case VK_UP: view->pan(0, -.05f); break;
		case VK_DOWN: view->pan(0, .05f); break;
		case VK_SPACE: if(view->data.synthetic) { advance_module_day(view->state); view->update_label(); } break;
		case 'S': if(view->data.synthetic) view->remember(); break;
		case 'L': if(view->data.synthetic) view->restore(); break;
		}
		return 0;
	}
	return DefWindowProcW(hwnd, message, key, value);
}
}

int run_world_preview(sys::state& state, int argc, wchar_t** argv) {
	const bool verify = argc == 4;
	const std::filesystem::path output = verify ? argv[3] : L"";
	auto report = output;
	report += L".txt";
	try {
		if(argc != 3 && !verify)
			throw std::runtime_error("Usage: Mercator.exe --synthetic-map ENGINE_ASSET_ROOT [CAPTURE.bmp]");
		const auto began = std::chrono::steady_clock::now();
		preview_data data;
		const game_module fixture{"synthetic-map", start, end, load_fixture, nullptr, &data};
		if(!start_module(state, fixture)) throw std::runtime_error("Synthetic scenario initialization failed");
		simple_fs::add_root(state.common_fs, argv[2]);

		preview view{state, data};
		state.win_ptr = std::make_unique<window::window_data_impl>();
		WNDCLASSW cls{};
		cls.style = CS_OWNDC;
		cls.lpfnWndProc = preview_proc;
		cls.hInstance = GetModuleHandleW(nullptr);
		cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		cls.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
		cls.lpszClassName = L"MercatorWorldPreview";
		if(!RegisterClassW(&cls)) throw std::runtime_error("Cannot register preview window");
		RECT rect{0, 0, view.width, view.height + panel_height};
		const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
		AdjustWindowRect(&rect, style, FALSE);
		view.hwnd = CreateWindowExW(0, cls.lpszClassName, L"Project Mercator - World Preview", style, CW_USEDEFAULT,
			CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, cls.hInstance, &view);
		if(!view.hwnd) throw std::runtime_error("Cannot create preview window");
		state.win_ptr->hwnd = view.hwnd;
		state.win_ptr->opengl_window_dc = GetDC(view.hwnd);
		view.panel = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 8, view.height + 4, view.width - 16,
			panel_height - 8, view.hwnd, nullptr, cls.hInstance, nullptr);
		SendMessageW(view.panel, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
		view.initialize();
		view.fit();
		view.update_label();
		const auto ready = std::chrono::steady_clock::now();
		if(verify) {
			view.draw();
			for(unsigned i = 0; i < 6; ++i)
				view.check((float(i % 3) + .5f) / 3.f, (float(i / 3) + .5f) / 2.f, uint16_t(i + 1));
			view.capture(output);
			view.pan(.11f, 0);
			view.zoom(1.22f);
			view.draw();
			view.check(.5f, .25f, 2);
			const auto p = view.screen(.5f, .25f);
			view.select(p.x, p.y);
			if(province::to_map_id(state.map_state.get_selected_province()) != 2)
				throw std::runtime_error("Selecting a province did not update engine state");
			view.remember();
			const auto saved_date = state.current_date;
			auto saved_hash = state.get_save_checksum();
			if(!advance_module_day(state) || state.current_date == saved_date)
				throw std::runtime_error("Synthetic calendar did not advance");
			view.restore();
			if(state.current_date != saved_date || !saved_hash.is_equal(state.get_save_checksum()))
				throw std::runtime_error("Synthetic save/load changed serialized state");

			const auto begin_frames = std::chrono::steady_clock::now();
			for(int i = 0; i < 60; ++i) { view.draw(); glFinish(); }
			PROCESS_MEMORY_COUNTERS memory{};
			K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
			std::ofstream out(report);
			out << "passed=dimensions,orientation,colors,pan,zoom,picking,calendar,save_roundtrip\n"
				<< "opengl=" << glGetString(GL_VERSION) << "\nrenderer=" << glGetString(GL_RENDERER)
				<< "\nms_to_ready=" << std::chrono::duration<double, std::milli>(ready - began).count()
				<< "\nmean_frame_ms_glfinish=" << std::chrono::duration<double, std::milli>(
					std::chrono::steady_clock::now() - begin_frames).count() / 60
				<< "\nworking_set_bytes=" << memory.WorkingSetSize << "\npeak_working_set_bytes=" << memory.PeakWorkingSetSize << '\n';
			return out && glGetError() == GL_NO_ERROR ? 0 : 1;
		}
		ShowWindow(view.hwnd, SW_SHOWNORMAL);
		while(!view.exit) {
			MSG message{};
			while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
				TranslateMessage(&message);
				DispatchMessageW(&message);
			}
			if(!IsIconic(view.hwnd)) {
				view.draw();
				SwapBuffers(state.win_ptr->opengl_window_dc);
			} else Sleep(20);
		}
		return 0;
	} catch(std::exception const& error) {
		if(verify) std::ofstream(report) << error.what() << '\n';
		else window::emit_error_message(error.what(), false);
		return 1;
	}
}
}
