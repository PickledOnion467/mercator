#pragma once
#include <execution>
#include "original_fonts_win.hpp"

namespace extension {
namespace {
struct preview_font_sampler {
	GLenum min_filter = GL_LINEAR_MIPMAP_NEAREST;
	float lod_bias = 0.f;
};

// The installed mapname effect requests linear filtering within and across mip levels.
constexpr preview_font_sampler preview_stock_font_sampler{GL_LINEAR_MIPMAP_LINEAR, -1.f};

void set_preview_font_sampler(GLint last_mip, preview_font_sampler sampler) {
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, last_mip);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, last_mip ? sampler.min_filter : GL_LINEAR);
	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, sampler.lod_bias);
}

struct preview_label_scene {
	glm::vec2 center{};
	float zoom = 0.f, displacement = 0.f, pixels_per_texel = 0.f;
	int width = 0, height = 0, dpi_font = 0;
	unsigned selected = 0;
	bool perspective = false, uniform_scale = false;
	bool operator==(preview_label_scene const&) const = default;
};

// EU4 builds each country name once as a mesh in map space and projects it with the camera, so a name keeps its
// size on the map while zooming. Mercator lays names out once in map texels with these bounds and reprojects them.
struct preview_label_limits {
	float minimum_line = 0.f, maximum_line = 0.f, ordinary_line = 0.f;
	unsigned minimum_provinces = 0;
	// Of the nine samples across each glyph, how many must fall on the country's land. The centre always must.
	unsigned owned_samples = 9;
};
// Owner value for water in the map-space layout: EU4 writes names straight across lakes and seas (Novgorod over Ladoga
// and Onega, Sweden over the Gulf of Bothnia), so water samples never count against a glyph.
constexpr uint32_t preview_label_water = UINT32_MAX - 1;
// Lake water: crossed freely, and counted with the country's land when judging how much of a name stands on it.
constexpr uint32_t preview_label_lake = UINT32_MAX - 2;
// Line heights in map texels, read from the registered live Baltic view (1.55 px per texel). Mapfont capitals are
// 0.6 of its 100-unit line; the smallest name there (Rostov) has 6 px capitals, a line of about 6.5 texels. No name is
// capped by a screen size.
// EU4's names run across lakes and overhang their borders a little (Novgorod over Ladoga and Onega), so a glyph may
// leave two of its nine samples off the country's land.
// minimum_provinces is set from NGraphics.MIN_PROVINCES_FOR_NAME_ON_MAP when the names are laid out (layout_map).
constexpr preview_label_limits preview_map_label_limits{6.5f, 160.f, 22.f, 0, 7};

struct preview_label_ink {
	glm::vec2 corner{}, along{}, down{};
	glm::vec2 at(float x, float y) const { return corner + along * x + down * y; }
};

bool label_ink_overlap(preview_label_ink const& a, preview_label_ink const& b) {
	const auto gap = a.at(.5f, .5f) - b.at(.5f, .5f);
	for(const auto direction : {a.along, a.down, b.along, b.down}) {
		const auto axis = glm::normalize(direction);
		const auto extent = [&](auto const& quad) {
			return .5f * (std::abs(glm::dot(axis, quad.along)) + std::abs(glm::dot(axis, quad.down)));
		};
		if(std::abs(glm::dot(axis, gap)) >= extent(a) + extent(b) + 1.f) return false;
	}
	return true;
}

struct preview_label_chord {
	glm::vec2 center;
	float width;
};

template<class Owns>
preview_label_chord trace_label_chord(glm::vec2 center, glm::vec2 axis, float half_limit, Owns owns) {
	const auto reach = [&](glm::vec2 direction) {
		constexpr float step = 4.f;
		float inside = 0.f;
		while(inside < half_limit) {
			float limit = std::min(inside + step, half_limit);
			if(owns(center + direction * limit)) {
				inside = limit;
				continue;
			}
			while(limit - inside > 1.f) {
				const float mid = .5f * (inside + limit);
				if(owns(center + direction * mid)) inside = mid;
				else limit = mid;
			}
			break;
		}
		return inside;
	};
	if(!owns(center)) return {center, 0.f};
	const auto backward = reach(-axis), forward = reach(axis);
	return {center + (.5f * (forward - backward)) * axis, forward + backward};
}

struct preview_label_record {
	unsigned country;
	uint32_t first, last;
	RECT bounds;
	float line_pixels, turn_degrees;
};

class preview_labels {
	struct glyph_run {
		SIZE size{};
		glm::vec4 uv{};
		glm::ivec2 ink_y{};
		size_t first = 0, last = 0;
		float ink_area = 0.f;
		// lo: the leftmost ink in font units before the run was shifted to start at zero; advance: the summed advances
		// and kerning, EU4's measured width (FUN_14159e510).
		int lo = 0, advance = 0;
	};
	struct sprite {
		glm::vec4 screen, uv;
		glm::vec2 y_axis{};
	};
	struct font_metric { int x, y, w, h, left, top, advance; };
	// The installed font's metrics, kept so province names can be relaid when a province changes hands.
	std::array<font_metric, 256> font_metrics{};
	std::vector<int8_t> font_kerning;
	int font_atlas_w = 0, font_atlas_h = 0;
	std::vector<glyph_run> runs;
	// Province names: glyph runs in font units, their glyphs laid out once in map texels, and the projection.
	std::vector<glyph_run> province_runs;
	std::vector<sprite> province_glyph_source, province_sprites;
	std::vector<preview_label_ink> province_map_ink;
	std::vector<glm::vec4> province_map_uv;
	bool province_layout_valid = false;
	// Each province's own laid-out name. It depends on the province's shape and its name alone, so only the provinces in
	// province_stale (renamed since the last layout) are laid out again; province_map_ink is all of them in id order.
	struct province_name_layout { std::vector<preview_label_ink> ink; std::vector<glm::vec4> uv; };
	std::vector<province_name_layout> province_layouts;
	std::vector<size_t> province_stale;
	// The province's bounds and pixel moments, as EU4 keeps them per province (FUN_140fd5b70 sums +0x48..+0x70).
	struct province_moments { double n = 0., x = 0., y = 0., xx = 0., yy = 0., xy = 0.; };
	std::vector<glm::ivec4> province_bounds;
	std::vector<province_moments> province_sums;
	std::optional<preview_label_scene> province_cached;
	GLuint province_vao = 0, province_buffer = 0;
	std::vector<unsigned> order;
	std::vector<sprite> sprites, glyphs;
	std::vector<preview_label_ink> ink, candidate_ink, fitted_ink;
	std::vector<preview_label_record> placed;
	// The map-space layout (texel coordinates); `placed` and `ink` hold its projection for the current camera.
	std::vector<preview_label_record> map_placed;
	std::vector<preview_label_ink> map_ink;
	bool map_layout_valid = false;
	std::optional<preview_label_scene> cached;
	size_t layout_count = 0;
	double layout_milliseconds = 0.;
	GLuint texture = 0, program = 0, vao = 0, buffer = 0;
	int installed_line_height = 0;
	GLint installed_last_mip = 0;
	std::filesystem::path installed_atlas;

	template<class Load>
	bool initialize_installed(preview_catalog const& catalog, Load load) {
		const std::filesystem::path definition = L"gfx/fonts/Mapfont.fnt";
		std::ifstream font(catalog.asset(definition));
		if(!font) return false;
		using metric = font_metric;
		std::array<metric, 256> metrics{};
		std::vector<int8_t> kern(256 * 256);
		int atlas_w = 0, atlas_h = 0, line_height = 0;
		std::filesystem::path atlas_page = L"Mapfont.dds";
		bool has_page = false;
		for(std::string line; std::getline(font, line);) {
			const auto number = [&](std::string_view key) {
				const auto at = line.find(key);
				int value = 0;
				if(at != line.npos) std::from_chars(line.data() + at + key.size(), line.data() + line.size(), value);
				return value;
			};
			if(line.starts_with("common ")) {
				atlas_w = number(" scaleW=");
				atlas_h = number(" scaleH=");
				line_height = number(" lineHeight=");
				if(number(" pages=") > 1) return false;
			} else if(line.starts_with("page ")) {
				const auto file_key = line.find(" file=\"");
				const auto closing_quote = file_key == line.npos ? line.npos : line.find('"', file_key + 7);
				if(number(" id=") || has_page || closing_quote == line.npos || closing_quote == file_key + 7) return false;
				const std::string_view clean(line.data() + file_key + 7, closing_quote - file_key - 7);
				atlas_page = simple_fs::utf8_to_native(clean);
				if(atlas_page.has_root_path() || atlas_page.extension() != L".dds" ||
						std::find(atlas_page.begin(), atlas_page.end(), std::filesystem::path(L"..")) != atlas_page.end()) return false;
				has_page = true;
			} else if(line.starts_with("char ")) {
				const auto id = unsigned(number(" id="));
				if(id >= metrics.size() || number(" page=") != 0) continue;
				metric m{number(" x="), number(" y="), number(" width="), number(" height="),
					number(" xoffset="), number(" yoffset="), number(" xadvance=")};
				if(m.x < 0 || m.y < 0 || m.w < 0 || m.h < 0 || m.x > atlas_w || m.y > atlas_h ||
						m.w > atlas_w - m.x || m.h > atlas_h - m.y || std::abs(int64_t(m.left)) > line_height ||
						std::abs(int64_t(m.top)) > line_height || m.advance <= 0 || m.advance > line_height * int64_t(2)) continue;
				metrics[id] = m;
			} else if(line.starts_with("kerning ")) {
				const auto first = unsigned(number(" first=")), second = unsigned(number(" second="));
				const auto amount = number(" amount=");
				if(first < 256 && second < 256 && amount >= -64 && amount <= 64) kern[first * 256 + second] = int8_t(amount);
			}
		}
		if(line_height <= 0 || line_height > 1024 || atlas_w <= 0 || atlas_h <= 0 ||
				!metrics['?'].advance || !metrics['A'].advance) return false;
		uint32_t width = 0, height = 0;
		const auto atlas_path = catalog.asset(definition.parent_path() / atlas_page);
		texture = load(atlas_path, width, height);
		if(!texture || width != uint32_t(atlas_w) || height != uint32_t(atlas_h)) {
			glDeleteTextures(1, &texture);
			texture = 0;
			return false;
		}
		installed_line_height = line_height;
		installed_atlas = atlas_path;
		glBindTexture(GL_TEXTURE_2D, texture);
		for(auto size = std::max(width, height); size > 1; size >>= 1u) {
			GLint mip_width = 0;
			glGetTexLevelParameteriv(GL_TEXTURE_2D, installed_last_mip + 1, GL_TEXTURE_WIDTH, &mip_width);
			if(!mip_width) break;
			++installed_last_mip;
		}
		if(uint64_t(width) * height <= 16 * 1024 * 1024) {
			std::vector<uint8_t> atlas(size_t(width) * height * 4);
			glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, atlas.data());
			for(auto& m : metrics) if(m.w && m.h) {
				int left = m.w, top = m.h, right = -1, bottom = -1;
				for(int y = 0; y < m.h; ++y) for(int x = 0; x < m.w; ++x) {
					if(atlas[(size_t(m.y + y) * width + m.x + x) * 4 + 3] < 7) continue;
					left = std::min(left, x); top = std::min(top, y);
					right = std::max(right, x); bottom = std::max(bottom, y);
				}
				if(right < left) { m.w = m.h = 0; continue; }
				m.x += left; m.left += left;
				m.y += top; m.top += top;
				m.w = right - left + 1;
				m.h = bottom - top + 1;
			}
		}
		font_metrics = metrics;
		font_kerning = kern;
		font_atlas_w = atlas_w;
		font_atlas_h = atlas_h;
		const auto build_run = [&](std::wstring text, bool uppercase, glyph_run& run, std::vector<sprite>& out) {
			return build_glyph_run(std::move(text), uppercase, run, out);
		};
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			auto const& entry = catalog.countries[i];
			if((!entry.capital && !entry.has_label_anchor && entry.first_path == entry.last_path) || entry.name.empty()) continue;
			if(build_run(entry.name, true, runs[i], glyphs)) order.push_back(i);
		}
		// Province names keep their localized case; Mapfont's lower case is Trajan's small capitals.
		province_runs.assign(catalog.names.size(), {});
		province_layouts.clear();
		for(size_t id = 1; id < catalog.names.size() && id < catalog.province_texts.size(); ++id)
			if(catalog.province_texts[id].authored && named_on_map(catalog, id) && !catalog.names[id].empty())
				build_glyph_run(catalog.province_name(id), false, province_runs[id], province_glyph_source);
		return true;
	}

	// Lays a name's glyphs out in font units along one baseline starting at zero.
	// spaces: that many spaces after every character but the last, as EU4 spreads a province name (FUN_140fd5b70).
	// Each character advances by its xadvance plus kerning and nothing more, as every routine of EU4's bitmap font
	// that applies kerning does (the measure FUN_14159e510, the mesh builders FUN_14159da60 and FUN_14159c600, and
	// FUN_141596660, FUN_1415988e0, FUN_14159b470, FUN_14159b7c0, FUN_14159ec30, FUN_14159f510).
	// characters: when given, receives each sprite's character index in the laid-out string, and characters_total its length.
	bool build_glyph_run(std::wstring text, bool uppercase, glyph_run& run, std::vector<sprite>& out, int spaces = 0,
			std::vector<int>* characters = nullptr, int* characters_total = nullptr, std::string* laid = nullptr) const {
		const int line_height = installed_line_height;
		if(!line_height) return false;
		if(uppercase) CharUpperBuffW(text.data(), DWORD(text.size()));
		std::string narrow(text.size(), '?');
		auto size = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, text.data(), int(text.size()),
			narrow.data(), int(narrow.size()), "?", nullptr);
		if(size <= 0) return false;
		if(spaces > 0) {
			std::string spread;
			for(int j = 0; j < size; ++j) {
				spread.push_back(narrow[j]);
				if(j + 1 < size) spread.append(size_t(spaces), ' ');
			}
			narrow = std::move(spread);
			size = int(narrow.size());
		}
		run = {};
		run.first = out.size();
		run.ink_y = {std::numeric_limits<int>::max(), std::numeric_limits<int>::lowest()};
		int x = 0, lo = 0, hi = 0, previous = 0;
		for(int j = 0; j < size; ++j) {
			unsigned id = static_cast<unsigned char>(narrow[j]);
			if(!font_metrics[id].advance) id = '?';
			const auto& m = font_metrics[id];
			if(previous) x += font_kerning[previous * 256 + id];
			if(m.w && m.h) {
				run.ink_area += float(m.w) * m.h;
				const int left = x + m.left;
				lo = std::min(lo, left);
				hi = std::max(hi, left + m.w);
				run.ink_y.x = std::min(run.ink_y.x, m.top);
				run.ink_y.y = std::max(run.ink_y.y, m.top + m.h);
				out.push_back({{left, m.top, left + m.w, m.top + m.h}, {float(m.x) / font_atlas_w, float(m.y) / font_atlas_h,
					float(m.x + m.w) / font_atlas_w, float(m.y + m.h) / font_atlas_h}});
				if(characters) characters->push_back(j);
			}
			x += m.advance;
			previous = int(id);
		}
		run.last = out.size();
		if(run.first == run.last) return false;
		for(auto n = run.first; n < run.last; ++n) {
			out[n].screen.x -= float(lo);
			out[n].screen.z -= float(lo);
		}
		run.size = {std::max(x, hi) - lo, line_height};
		run.lo = lo;
		run.advance = x;
		if(characters_total) *characters_total = size;
		if(laid) *laid = narrow;
		return true;
	}

	bool initialize_fallback(preview_catalog const& catalog) {
		constexpr LONG atlas_width = 2048, line_height = 32, padding = 3;
		std::vector<POINT> offsets(catalog.countries.size());


		const auto dc = CreateCompatibleDC(nullptr);
		if(!dc) return false;
		const auto font = CreateFontW(-24, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, original_heading_face);
		if(!font) { DeleteDC(dc); return false; }
		const auto previous_font = SelectObject(dc, font);
		LONG x = padding, y = padding;
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			auto const& entry = catalog.countries[i];
			if((!entry.capital && !entry.has_label_anchor && entry.first_path == entry.last_path) || entry.name.empty()) continue;
			auto& run = runs[i];
			if(!GetTextExtentPoint32W(dc, entry.name.c_str(), int(entry.name.size()), &run.size) ||
					run.size.cx + 2 * padding >= atlas_width || run.size.cy > line_height)
				continue;
			if(x + run.size.cx + padding >= atlas_width) {
				x = padding;
				y += line_height + padding * 2;
			}
			offsets[i] = {x, y};
			run.ink_y = {0, int(run.size.cy)};
			x += run.size.cx + padding * 2;
			order.push_back(i);
		}
		const auto atlas_height = y + line_height + padding;
		GLint limit = 0;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
		BITMAPINFO info{};
		info.bmiHeader.biSize = sizeof(info.bmiHeader);
		info.bmiHeader.biWidth = atlas_width;
		info.bmiHeader.biHeight = -atlas_height;
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		void* storage = nullptr;
		const auto bitmap = atlas_height <= limit && atlas_width <= limit ?
			CreateDIBSection(dc, &info, DIB_RGB_COLORS, &storage, nullptr, 0) : nullptr;
		if(!bitmap || !storage) {
			if(bitmap) DeleteObject(bitmap);
			SelectObject(dc, previous_font);
			DeleteObject(font);
			DeleteDC(dc);
			return false;
		}
		const auto previous_bitmap = SelectObject(dc, bitmap);
		PatBlt(dc, 0, 0, atlas_width, atlas_height, BLACKNESS);
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(255, 255, 255));
		for(const auto i : order) {
			auto const& entry = catalog.countries[i];
			const auto at = offsets[i];
			auto& run = runs[i];
			TextOutW(dc, at.x, at.y, entry.name.c_str(), int(entry.name.size()));
			run.uv = {float(at.x) / atlas_width, float(at.y) / atlas_height,
				float(at.x + run.size.cx) / atlas_width, float(at.y + run.size.cy) / atlas_height};
		}
		GdiFlush();
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlas_width, atlas_height, 0, GL_BGRA, GL_UNSIGNED_BYTE, storage);
		ogl::set_gltex_parameters(texture, GL_TEXTURE_2D, GL_LINEAR, GL_CLAMP_TO_EDGE);
		SelectObject(dc, previous_bitmap);
		SelectObject(dc, previous_font);
		DeleteObject(bitmap);
		DeleteObject(font);
		DeleteDC(dc);
		return true;
	}

public:
	void release() {
		glDeleteTextures(1, &texture);
		glDeleteProgram(program);
		glDeleteVertexArrays(1, &vao);
		glDeleteBuffers(1, &buffer);
		glDeleteVertexArrays(1, &province_vao);
		glDeleteBuffers(1, &province_buffer);
	}

	bool uses_installed_font() const { return installed_line_height != 0; }
	auto const& atlas_source() const { return installed_atlas; }
	GLint atlas_last_mip() const { return installed_last_mip; }
	void configure_atlas(preview_font_sampler sampler) {
		if(!uses_installed_font()) return;
		GLint bound = 0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
		glBindTexture(GL_TEXTURE_2D, texture);
		set_preview_font_sampler(installed_last_mip, sampler);
		glBindTexture(GL_TEXTURE_2D, GLuint(bound));
	}
	std::span<const preview_label_record> records() const { return placed; }
	std::span<const preview_label_ink> glyph_ink() const { return ink; }
	size_t layout_generation() const { return layout_count; }
	double layout_ms() const { return layout_milliseconds; }
	void invalidate_layout() {
		map_layout_valid = false;
		cached.reset();
	}
	// Relabels the countries (the dynasty map mode names each by its ruler's dynasty); an empty list restores the names.
	// Only with the installed font, whose runs are built per text; the fallback atlas keeps the country names.
	void rename_countries(preview_catalog const& catalog, std::vector<std::wstring> const& names) {
		if(!uses_installed_font()) return;
		glyphs.clear();
		order.clear();
		runs.assign(catalog.countries.size(), {});
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			auto const& entry = catalog.countries[i];
			const auto& text = i < names.size() && !names[i].empty() ? names[i] : entry.name;
			if((!entry.capital && !entry.has_label_anchor && entry.first_path == entry.last_path) || text.empty()) continue;
			if(build_glyph_run(text, true, runs[i], glyphs)) order.push_back(i);
		}
		invalidate_territory(catalog);
	}
	void invalidate_territory(preview_catalog const& catalog) {
		std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
			return catalog.countries[a].owned > catalog.countries[b].owned;
		});
		invalidate_layout();
	}

	template<class Load>
	bool initialize(preview_catalog const& catalog, Load load) {
		runs.resize(catalog.countries.size());
		order.reserve(catalog.countries.size());
		const bool installed = initialize_installed(catalog, load);
		if(!installed) font_audit_note("fallback", "map labels", L"Mapfont unavailable");
		if(!installed && !initialize_fallback(catalog)) return false;
		invalidate_territory(catalog);
		sprites.reserve(uses_installed_font() ? glyphs.size() : order.size());
		placed.reserve(order.size());
		ink.reserve(uses_installed_font() ? glyphs.size() : order.size());
		constexpr char vertex[] = R"GLSL(
layout(location=0) in vec4 box;
layout(location=1) in vec4 glyphs;
layout(location=2) in vec2 y_axis;
out vec2 uv;
void main() {
	vec2 corner = vec2(gl_VertexID % 2, gl_VertexID / 2);
	gl_Position = vec4(box.xy + box.zw * corner.x + y_axis * corner.y, 0.0, 1.0);
	uv = mix(glyphs.xy, glyphs.zw, corner);
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
uniform sampler2D atlas;
uniform bool installed;
uniform float opacity;
in vec2 uv;
out vec4 frag_color;
void main() {
	if(installed) {
		vec4 letter = texture(atlas, uv);
		letter.a *= opacity;
		if(letter.a < 0.025) discard;
		frag_color = letter;
		return;
	}
	vec2 texel = 1.0 / vec2(textureSize(atlas, 0));
	float glyph = texture(atlas, uv).r;
	float edge = max(max(texture(atlas, uv + vec2(texel.x, 0.0)).r, texture(atlas, uv - vec2(texel.x, 0.0)).r),
		max(texture(atlas, uv + vec2(0.0, texel.y)).r, texture(atlas, uv - vec2(0.0, texel.y)).r));
	float alpha = max(glyph, 0.9 * edge);
	if(alpha < 0.04) discard;
	frag_color = vec4(mix(vec3(0.07, 0.08, 0.09), vec3(0.99, 0.97, 0.90), glyph / alpha), alpha * opacity);
}
)GLSL";
		program = ogl::create_program(vertex, fragment);
		glGenVertexArrays(1, &vao);
		glGenBuffers(1, &buffer);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, buffer);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(sprite), nullptr);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(sprite), reinterpret_cast<void*>(offsetof(sprite, uv)));
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(sprite), reinterpret_cast<void*>(offsetof(sprite, y_axis)));
		for(GLuint attribute : {0u, 1u, 2u}) {
			glEnableVertexAttribArray(attribute);
			glVertexAttribDivisor(attribute, 1);
		}
		glGenVertexArrays(1, &province_vao);
		glGenBuffers(1, &province_buffer);
		glBindVertexArray(province_vao);
		glBindBuffer(GL_ARRAY_BUFFER, province_buffer);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(sprite), nullptr);
		glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(sprite), reinterpret_cast<void*>(offsetof(sprite, uv)));
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(sprite), reinterpret_cast<void*>(offsetof(sprite, y_axis)));
		for(GLuint attribute : {0u, 1u, 2u}) {
			glEnableVertexAttribArray(attribute);
			glVertexAttribDivisor(attribute, 1);
		}
		return true;
	}

	// Province names follow one smooth arc fitted to their own province and never leave it. The arc is the
	// weighted least-squares quadratic of the province's texels in its principal-axis frame (weights: distance from
	// the province edge), between the 5th and 95th percentiles along the axis, with the bow held to 12% of the chord.
	// A nearly round province (elongation under 1.25) uses its authored text rotation from map/positions.txt.
	// The name starts at EU4's size and spread (eu4_line_length below, times the authored height entry) and shrinks until all nine
	// samples of every letter lie inside the province; failing that, a straight line through the deepest point is
	// tried, and a province with no fit gets no name. The arc and the inside test are Mercator's, not traced.
	template<class ProvinceTexel>
	void layout_province_names(preview_catalog const& catalog, ProvinceTexel province_at, glm::ivec2 map_size) {
		province_map_ink.clear();
		province_map_uv.clear();
		if(!uses_installed_font()) return;
		const size_t count = std::min(province_runs.size(), catalog.province_texts.size());
		if(province_layouts.size() != count) {
			province_bounds.assign(count, glm::ivec4(INT_MAX, INT_MAX, INT_MIN, INT_MIN));
			province_sums.assign(count, {});
			for(int y = 0; y < map_size.y; ++y) for(int x = 0; x < map_size.x; ++x) {
				const size_t id = province_at(x, y);
				if(id >= count) continue;
				auto& box = province_bounds[id];
				box = {std::min(box.x, x), std::min(box.y, y), std::max(box.z, x), std::max(box.w, y)};
				auto& m = province_sums[id];
				m.n += 1.; m.x += x; m.y += y; m.xx += double(x) * x; m.yy += double(y) * y; m.xy += double(x) * y;
			}
			province_layouts.assign(count, {});
			province_stale.clear();
			for(size_t id = 1; id < count; ++id) province_stale.push_back(id);
		}
		std::ranges::sort(province_stale);
		province_stale.erase(std::unique(province_stale.begin(), province_stale.end()), province_stale.end());
		const auto lay_out = [&](size_t id) {
			province_layouts[id] = {};
			layout_province_name(catalog, province_at, map_size, id, province_layouts[id]);
		};
		// Each name writes only its own entry, so the order does not matter. A few renamed provinces are not worth the threads.
		if(province_stale.size() < 32) for(const auto id : province_stale) lay_out(id);
		else std::for_each(std::execution::par, province_stale.begin(), province_stale.end(), lay_out);
		province_stale.clear();
		for(auto const& name : province_layouts) {
			province_map_ink.insert(province_map_ink.end(), name.ink.begin(), name.ink.end());
			province_map_uv.insert(province_map_uv.end(), name.uv.begin(), name.uv.end());
		}
	}

	// One province's name; out stays empty when it has none or none fits.
	template<class ProvinceTexel>
	void layout_province_name(preview_catalog const& catalog, ProvinceTexel province_at, glm::ivec2 map_size, size_t id,
			province_name_layout& out) const {
		// EU4's name size (FUN_140fd5b70): the regression line of y on x across the province's box, or of x on y when
		// that one is at least 1.2 times as long squared, has length L; the name's line height is the smaller of
		// 0.7 L / (text width / text height) [0x141dc15a8] and 0.5 pixels / L [0x141d99d94], half the province's
		// mean thickness across the line. When the second is the smaller, EU4 keeps it and spreads the name instead:
		// k = 1 to 19 spaces after every character (DAT_141c3d974 is " "), keeping the widest spread whose width at that
		// height is still under 0.7 L.
		// EU4 then clips each line to the name's own pixels (FUN_140fd5b70 with FUN_141570230 and FUN_140fd3120): the
		// line is rasterised as a Bresenham line between its truncated endpoints and only its longest unbroken stretch of
		// points inside the province is kept, its first and last points becoming the line's ends. This is tried with the
		// lines as fitted and shifted 3 texels either side along their normals (offsets -1, 0, +1 in that order; a shifted
		// try needs all four shifted ends inside the map), a stretch replacing the kept one only when it has more points.
		// For province names the sea does not count as inside (FUN_1410af270 sets the sea byte +0x3a to 0), but lakes always
		// do: FUN_140fd3120 counts any province with static flag +0x228 bit 0x10, which FUN_14087b9e0 sets for provinces in
		// the map's list at +0x470, the third of default.map's sea_starts, only_used_for_random and lakes lists
		// (+0x440 clears the land bit 0x08, +0x458 sets +0x229 bit 0x40).
		const auto inside_province = [&](int x, int y, size_t id) {
			const size_t at = size_t(province_at(x, y));
			return at == id || (at < catalog.lakes.size() && catalog.lakes[at]);
		};
		std::vector<glm::ivec2> line_points;
		glm::vec4 eu4_ends{};
		const auto eu4_line_length = [&](size_t id) -> double {
			auto const& m = province_sums[id];
			auto const box = province_bounds[id];
			const double dx = m.n * m.xx - m.x * m.x, dy = m.n * m.yy - m.y * m.y, cross = m.n * m.xy - m.x * m.y;
			if(dx == 0. || dy == 0.) return 0.;
			const float x0 = float(box.x), x1 = float(box.z + 1), y0 = float(box.y), y1 = float(box.w + 1);
			const float mean_x = float(m.x / m.n), mean_y = float(m.y / m.n);
			const float slope_yx = float(cross / dx), slope_xy = float(cross / dy);
			const glm::vec4 fitted_a{x0, slope_yx * x0 + (mean_y - slope_yx * mean_x), x1, slope_yx * x1 + (mean_y - slope_yx * mean_x)};
			const glm::vec4 fitted_b{slope_xy * y0 + (mean_x - slope_xy * mean_y), y0, slope_xy * y1 + (mean_x - slope_xy * mean_y), y1};
			glm::vec4 kept_a = fitted_a, kept_b = fitted_b;
			int count_a = 0, count_b = 0;
			const auto walk = [&](glm::vec4 line, glm::vec4& kept, int& kept_count) {
				int ax = int(line.x), ay = int(line.y), bx = int(line.z), by = int(line.w);
				line_points.clear();
				const int step_x = ax < bx ? 1 : -1, step_y = ay < by ? 1 : -1, span_x = std::abs(bx - ax), span_y = -std::abs(by - ay);
				for(int error = span_x + span_y;;) {
					line_points.push_back({ax, ay});
					if(ax == bx && ay == by) break;
					const int twice = 2 * error;
					if(twice >= span_y) { error += span_y; ax += step_x; }
					if(twice <= span_x) { error += span_x; ay += step_y; }
				}
				int best = 0, best_end = 0, current = 0;
				for(size_t i = 0; i < line_points.size(); ++i) {
					const auto point = line_points[i];
					// Points off the map are skipped without ending a run (FUN_140fd3120).
					if(point.x < 0 || point.y < 0 || point.x >= map_size.x || point.y >= map_size.y) continue;
					const bool in = inside_province(point.x, point.y, id);
					current = in ? current + 1 : 0;
					if(current > best) { best = current; best_end = int(i); }
				}
				if(best > kept_count && best > 1) {
					const auto first = line_points[size_t(best_end - best + 1)], last = line_points[size_t(best_end)];
					kept = {float(first.x), float(first.y), float(last.x), float(last.y)};
					kept_count = best;
				}
			};
			for(int offset = -1; offset <= 1; ++offset) {
				glm::vec4 line_a = fitted_a, line_b = fitted_b;
				if(offset != 0) {
					const glm::vec2 along_a{kept_a.z - kept_a.x, kept_a.w - kept_a.y}, along_b{kept_b.z - kept_b.x, kept_b.w - kept_b.y};
					const float length_a = glm::length(along_a), length_b = glm::length(along_b);
					if(length_a <= 0.f || length_b <= 0.f) continue;
					const glm::vec2 shift_a = float(offset) * 3.f * glm::vec2(-along_a.y, along_a.x) / length_a;
					const glm::vec2 shift_b = float(offset) * 3.f * glm::vec2(-along_b.y, along_b.x) / length_b;
					line_a += glm::vec4(shift_a, shift_a);
					line_b += glm::vec4(shift_b, shift_b);
					const auto on_map = [&](glm::vec4 l) {
						return l.x >= 0.f && l.y >= 0.f && l.z >= 0.f && l.w >= 0.f && l.x < float(map_size.x) && l.z < float(map_size.x)
							&& l.y < float(map_size.y) && l.w < float(map_size.y);
					};
					if(!on_map(line_a) || !on_map(line_b)) continue;
				}
				walk(line_a, kept_a, count_a);
				walk(line_b, kept_b, count_b);
			}
			const glm::vec2 da{kept_a.z - kept_a.x, kept_a.w - kept_a.y}, db{kept_b.z - kept_b.x, kept_b.w - kept_b.y};
			const double along_a = double(da.x) * da.x + double(da.y) * da.y, along_b = double(db.x) * db.x + double(db.y) * db.y;
			eu4_ends = along_b < along_a * 1.2 ? kept_a : kept_b;
			return std::sqrt(along_b < along_a * 1.2 ? along_a : along_b);
		};
		std::vector<uint16_t> depth;
		std::vector<float> reach;
		const auto& run = province_runs[id];
		const auto box = province_bounds[id];
		if(run.first == run.last || box.z < box.x || box.z - box.x > map_size.x / 2) return;
		const int w = box.z - box.x + 3, h = box.w - box.y + 3;
		// Distance from the province edge (city-block), with a one-texel border outside it.
		depth.assign(size_t(w) * h, 0);
		for(int y = 1; y + 1 < h; ++y) for(int x = 1; x + 1 < w; ++x)
			if(province_at(box.x + x - 1, box.y + y - 1) == id) depth[size_t(y) * w + x] = UINT16_MAX;
		for(int y = 1; y < h; ++y) for(int x = 1; x < w; ++x) {
			auto& d = depth[size_t(y) * w + x];
			if(d) d = uint16_t(std::min<int>(d, std::min(depth[size_t(y - 1) * w + x], depth[size_t(y) * w + x - 1]) + 1));
		}
		for(int y = h - 2; y >= 0; --y) for(int x = w - 2; x >= 0; --x) {
			auto& d = depth[size_t(y) * w + x];
			if(d) d = uint16_t(std::min<int>(d, std::min(depth[size_t(y + 1) * w + x], depth[size_t(y) * w + x + 1]) + 1));
		}
		const glm::vec2 origin(float(box.x - 1), float(box.y - 1));
		const auto inside = [&](glm::vec2 point) {
			const auto local = point - origin;
			const int x = int(std::floor(local.x)), y = int(std::floor(local.y));
			return x >= 0 && y >= 0 && x < w && y < h && depth[size_t(y) * w + x] > 0;
		};
		double total = 0.;
		glm::dvec2 mean{}, deepest{};
		uint16_t deepest_value = 0;
		for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x) if(const auto d = depth[size_t(y) * w + x]) {
			mean += double(d) * glm::dvec2(x + .5, y + .5);
			total += d;
			if(d > deepest_value) { deepest_value = d; deepest = {x + .5, y + .5}; }
		}
		if(total <= 0.) return;
		mean /= total;
		double sxx = 0., syy = 0., sxy = 0.;
		for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x) if(const auto d = depth[size_t(y) * w + x]) {
			const auto p = glm::dvec2(x + .5, y + .5) - mean;
			sxx += d * p.x * p.x; syy += d * p.y * p.y; sxy += d * p.x * p.y;
		}
		const double spread = std::sqrt(.25 * (sxx - syy) * (sxx - syy) + sxy * sxy);
		const double major = .5 * (sxx + syy) + spread, minor = .5 * (sxx + syy) - spread;
		const auto& text = catalog.province_texts[id];
		glm::dvec2 axis = minor <= 0. || std::sqrt(major / minor) >= 1.25
			? glm::dvec2(std::cos(.5 * std::atan2(2. * sxy, sxx - syy)), std::sin(.5 * std::atan2(2. * sxy, sxx - syy)))
			: glm::dvec2(std::cos(text.rotation), -std::sin(text.rotation));
		if(axis.x < 0.) axis = -axis;
		const glm::dvec2 normal(-axis.y, axis.x);
		std::array<double, 9> m{};
		std::array<double, 3> r{};
		reach.clear();
		for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x) if(const auto d = depth[size_t(y) * w + x]) {
			const auto p = glm::dvec2(x + .5, y + .5) - mean;
			const double u = glm::dot(p, axis), v = glm::dot(p, normal);
			reach.push_back(float(u));
			const std::array<double, 3> basis{u * u, u, 1.};
			for(unsigned i = 0; i < 3; ++i) {
				r[i] += d * basis[i] * v;
				for(unsigned j = 0; j < 3; ++j) m[i * 3 + j] += d * basis[i] * basis[j];
			}
		}
		bool solved = true;
		for(unsigned c = 0; c < 3 && solved; ++c) {
			unsigned pivot = c;
			for(unsigned k = c + 1; k < 3; ++k) if(std::abs(m[k * 3 + c]) > std::abs(m[pivot * 3 + c])) pivot = k;
			if(std::abs(m[pivot * 3 + c]) < 1e-9) { solved = false; break; }
			for(unsigned j = 0; j < 3; ++j) std::swap(m[c * 3 + j], m[pivot * 3 + j]);
			std::swap(r[c], r[pivot]);
			for(unsigned k = 0; k < 3; ++k) if(k != c) {
				const double f = m[k * 3 + c] / m[c * 3 + c];
				for(unsigned j = 0; j < 3; ++j) m[k * 3 + j] -= f * m[c * 3 + j];
				r[k] -= f * r[c];
			}
		}
		std::sort(reach.begin(), reach.end());
		const double u0 = reach[size_t(.05 * (reach.size() - 1))], u1 = reach[size_t(.95 * (reach.size() - 1))];
		const double chord = u1 - u0;
		// EU4's size, and its spread when the province is too thin for the name at full width (eu4_line_length above).
		const double eu4_length = eu4_line_length(id);
		const float full_aspect = float(run.size.cx) / float(run.size.cy);
		const double by_width = .7 * eu4_length / full_aspect, by_area = eu4_length > 0. ? .5 * province_sums[id].n / eu4_length : 0.;
		glyph_run spread_run;
		std::vector<sprite> spread_glyphs;
		bool spaced = false;
		int spread_spaces = 0;
		const glm::vec4 line_ends = eu4_ends;
		if(eu4_length > 0. && by_area < by_width) {
			for(int spaces = 1; spaces < 20; ++spaces) {
				glyph_run trial;
				std::vector<sprite> trial_glyphs;
				if(!build_glyph_run(catalog.province_name(id), false, trial, trial_glyphs, spaces)) break;
				if(double(trial.size.cx) / double(trial.size.cy) >= .7 * eu4_length / by_area) break;
				spread_run = trial;
				spread_glyphs = std::move(trial_glyphs);
				spaced = true;
				spread_spaces = spaces;
			}
		}
		glyph_run const& shown = spaced ? spread_run : run;
		std::vector<sprite> const& shown_glyphs = spaced ? spread_glyphs : province_glyph_source;
		const float aspect = float(shown.size.cx) / float(shown.size.cy);
		const float middle_y = .5f * float(shown.ink_y.x + shown.ink_y.y);
		// Lay the name out along a curve given as points; true when every letter stays inside the province.
		std::vector<preview_label_ink> candidate;
		const auto place = [&](std::span<const glm::vec2> curve, float line) {
			std::array<float, 65> arc{};
			const size_t points = std::min(curve.size(), arc.size());
			for(size_t i = 1; i < points; ++i) arc[i] = arc[i - 1] + glm::length(curve[i] - curve[i - 1]);
			const float length = arc[points - 1];
			const float unit = line / float(shown.size.cy), width = unit * float(shown.size.cx);
			if(width > length) return false;
			const auto at = [&](float t) {
				t = std::clamp(t, 0.f, length);
				const auto it = std::lower_bound(arc.begin() + 1, arc.begin() + points, t);
				const auto n = std::min<size_t>(points - 1, size_t(it - arc.begin()));
				const float f = (t - arc[n - 1]) / std::max(arc[n] - arc[n - 1], .0001f);
				return glm::mix(curve[n - 1], curve[n], f);
			};
			for(const float share : {.5f, .42f, .58f}) {
				const float lead = std::clamp(share * length - .5f * width, 0.f, length - width);
				candidate.clear();
				bool fits = true;
				for(auto n = shown.first; n < shown.last && fits; ++n) {
					const auto glyph = shown_glyphs[n].screen;
					const float x = lead + .5f * (glyph.x + glyph.z) * unit;
					const float radius = std::max(.5f, .5f * unit * (glyph.z - glyph.x));
					auto forward = at(x + radius) - at(x - radius);
					if(glm::length(forward) < .0001f) { fits = false; break; }
					forward = glm::normalize(forward);
					const glm::vec2 down{-forward.y, forward.x};
					const preview_label_ink shape{at(x) + down * ((glyph.y - middle_y) * unit) - forward * (.5f * (glyph.z - glyph.x) * unit),
						forward * ((glyph.z - glyph.x) * unit), down * ((glyph.w - glyph.y) * unit)};
					for(float u : {0.f, .5f, 1.f}) for(float v : {0.f, .5f, 1.f}) if(!inside(shape.at(u, v))) fits = false;
					candidate.push_back(shape);
				}
				if(fits) return true;
			}
			return false;
		};
		std::array<glm::vec2, 65> curve{};
		bool fitted_name = false;
		// The scale (map texels per font unit) is then snapped down to the largest of EU4's fixed steps not above it, the
		// first step being the floor (FUN_140fd5b70 over the 16 floats at 0x141c357e0, set by FUN_1410af670; an engine
		// table, not a define).
		constexpr std::array<float, 16> eu4_name_scales{.01f, .02f, .03f, .04f, .05f, .06f, .07f, .08f, .09f, .1f, .15f, .2f,
			.4f, .8f, 1.6f, 3.2f};
		const float raw_scale = float(eu4_length > 0. ? std::min(by_width, by_area) : 0.) / float(shown.size.cy);
		float snapped_scale = eu4_name_scales.front();
		for(const float step : eu4_name_scales) if(step <= raw_scale) snapped_scale = step;
		const float eu4_line = eu4_length > 0. ? snapped_scale * float(shown.size.cy) * text.height : 0.f;
		const float largest = eu4_line;
		// EU4's name curve (FUN_140fd3850, called from FUN_140fd5b70) for a province whose authored text rotation is under
		// 0.02 (FUN_1410af270 sends the others to FUN_140fd7200, not traced, which keep Mercator's arc below). The glyphs are
		// first laid straight along the clipped line: the pen starts half the measured width before the line's midpoint and
		// the line box (lineHeight) is centred on it (FUN_14159da60). For each glyph a line through its centre c,
		// perpendicular to the name line (vertical when the line's ends differ by at most 0.01 [0x141dc14ec] in y), cut to
		// the box, is walked for its runs inside the province; among them one nearer to c wins unless the other is over 1.4
		// [0x141dc165c] times as long (FUN_140fd3120 with c as the preferred point). Its run's midpoint m (c with no run)
		// enters the mean M; the first and last glyphs give the ends F and E as 0.5 (m + c) [0x141d99d94]. Phantom points
		// C1 and C2 are built from F, M and E, the ends swapped when E lies left of F, and character i of n (spaces
		// included) is centred at t = i / (n - 1) on the Catmull-Rom spline through F, M and E (FUN_140fd8570), turned to
		// its tangent over 0.01 in t; names of at most two characters keep the line's direction. Each glyph keeps its
		// own size and is centred on the spline, except an apostrophe or full stop, which keeps its height in the line.
		// EU4 draws the result without testing that it stays inside the province.
		const auto place_eu4 = [&]() -> bool {
			glyph_run lay;
			std::vector<sprite> lay_glyphs;
			std::vector<int> lay_characters;
			int characters = 0;
			std::string laid;
			if(!build_glyph_run(catalog.province_name(id), false, lay, lay_glyphs, spread_spaces, &lay_characters, &characters, &laid))
				return false;
			const float unit = snapped_scale * text.height;
			glm::vec2 line_start{line_ends.x, line_ends.y}, line_end{line_ends.z, line_ends.w};
			if(line_end.x < line_start.x) std::swap(line_start, line_end);
			const auto span = line_end - line_start;
			if(glm::length(span) <= 0.f) return false;
			const auto forward = glm::normalize(span);
			const glm::vec2 down{-forward.y, forward.x};
			const auto middle_point = .5f * (line_start + line_end);
			const float pen = -float(lay.advance / 2), half_line = .5f * float(lay.size.cy);
			const float bx0 = float(box.x), by0 = float(box.y), bx1 = float(box.z + 1), by1 = float(box.w + 1);
			const size_t glyphs = lay_glyphs.size();
			std::vector<glm::vec2> centres(glyphs);
			glm::dvec2 sum{};
			glm::vec2 first_point{}, last_point{};
			for(size_t n = 0; n < glyphs; ++n) {
				const auto g = lay_glyphs[n].screen;
				const float cx = pen + g.x + float(lay.lo) + .5f * (g.z - g.x), cy = g.y + .5f * (g.w - g.y) - half_line;
				const auto c = middle_point + forward * (cx * unit) + down * (cy * unit);
				centres[n] = c;
				glm::vec2 a{}, b{};
				if(std::abs(line_end.y - line_start.y) <= .01f) {
					a = {c.x, by0};
					b = {c.x, by1};
				} else {
					const float slope = -(line_end.x - line_start.x) / (line_end.y - line_start.y), offset = c.y - slope * c.x;
					const auto clip = [&](float x) {
						float y = slope * x + offset;
						const float held = std::clamp(y, by0, by1);
						if(held != y) { x = (held - offset) / slope; y = held; }
						return glm::vec2{x, y};
					};
					a = clip(bx0);
					b = clip(bx1);
				}
				{
					int ax = int(a.x), ay = int(a.y), ex = int(b.x), ey = int(b.y);
					line_points.clear();
					const int step_x = ax < ex ? 1 : -1, step_y = ay < ey ? 1 : -1, span_x = std::abs(ex - ax), span_y = -std::abs(ey - ay);
					for(int error = span_x + span_y;;) {
						line_points.push_back({ax, ay});
						if(ax == ex && ay == ey) break;
						const int twice = 2 * error;
						if(twice >= span_y) { error += span_y; ax += step_x; }
						if(twice <= span_x) { error += span_x; ay += step_y; }
					}
				}
				const int px = int(c.x), py = int(c.y);
				int best = 0, best_start = 0, best_closest = INT_MAX, current = 0;
				const auto close_run = [&](int after) {
					if(!current) return;
					const int from = after - current;
					int closest = INT_MAX;
					for(int k = std::max(from, 0); k < after; ++k) {
						const int dx = line_points[size_t(k)].x - px, dy = line_points[size_t(k)].y - py;
						closest = std::min(closest, dx * dx + dy * dy);
					}
					const float fresh = float(current) * (closest < best_closest ? 1.4f : 1.f);
					const float kept = float(best) * (best_closest < closest ? 1.4f : 1.f);
					if(int(kept) < int(fresh)) { best = current; best_start = from; best_closest = closest; }
				};
				for(size_t k = 0; k < line_points.size(); ++k) {
					const auto point = line_points[k];
					if(point.x < 0 || point.y < 0 || point.x >= map_size.x || point.y >= map_size.y) continue;
					if(inside_province(point.x, point.y, id)) ++current;
					else { close_run(int(k)); current = 0; }
				}
				close_run(int(line_points.size()));
				glm::vec2 m = c;
				if(best > 0) {
					const auto p0 = line_points[size_t(std::max(best_start, 0))], p1 = line_points[size_t(std::max(best_start + best - 1, 0))];
					m = .5f * (glm::vec2(p0) + glm::vec2(p1));
				}
				sum += glm::dvec2(m);
				if(n == 0) first_point = .5f * (m + c);
				if(n + 1 == glyphs) last_point = .5f * (m + c);
			}
			if(!glyphs) return false;
			const glm::dvec2 mean_point = sum / double(glyphs);
			glm::dvec2 f(first_point), e(last_point);
			const auto unit_of = [](glm::dvec2 v) { const double l = std::sqrt(v.x * v.x + v.y * v.y); return l > 0. ? v / l : v; };
			const auto u = unit_of(mean_point - e);
			const auto v = f - mean_point;
			const double a1 = v.x * u.x + v.y * u.y, b1 = v.y * u.x - v.x * u.y;
			const auto vh = unit_of(v);
			glm::dvec2 c1{vh.x * a1 - vh.y * b1 + f.x, vh.y * a1 + vh.x * b1 + f.y};
			const auto w = e - mean_point;
			const auto z = unit_of(mean_point - f);
			const double a2 = w.x * z.x + w.y * z.y, b2 = z.y * w.x - w.y * z.x;
			const auto wh = unit_of(w);
			glm::dvec2 c2{wh.y * b2 + wh.x * a2 + e.x, wh.y * a2 - wh.x * b2 + e.y};
			if(e.x < f.x) { std::swap(f, e); std::swap(c1, c2); }
			const auto catmull = [](glm::vec2 p0, glm::vec2 p1, glm::vec2 p2, glm::vec2 p3, float t) {
				const float t2 = t * t, t3 = t2 * t;
				return .5f * ((2.f * t2 - t3 - t) * p0 + (3.f * t3 - 5.f * t2 + 2.f) * p1 + (4.f * t2 - 3.f * t3 + t) * p2 + (t3 - t2) * p3);
			};
			const glm::vec2 P0(c1), P1(f), P2(mean_point), P3(e), P4(c2);
			candidate.clear();
			for(size_t n = 0; n < glyphs; ++n) {
				const int character = lay_characters[n];
				float t = characters > 1 ? float(character) / float(characters - 1) : 1.f;
				const bool second = t > .5f;
				if(second) t -= .5f;
				t += t;
				const auto at = [&](float s) { return second ? catmull(P1, P2, P3, P4, s) : catmull(P0, P1, P2, P3, s); };
				const auto point = at(t);
				glm::vec2 tangent = t <= .5f ? at(t + .01f) - point : point - at(t - .01f);
				if(characters <= 2 || glm::length(tangent) <= 0.f) tangent = forward;
				tangent = glm::normalize(tangent);
				const glm::vec2 across{-tangent.y, tangent.x};
				const auto g = lay_glyphs[n].screen;
				const float gw = (g.z - g.x) * unit, gh = (g.w - g.y) * unit;
				auto centre = point;
				const char letter = laid[size_t(character)];
				if(letter == '\'' || letter == '.') centre += across * ((g.y + .5f * (g.w - g.y) - half_line) * unit);
				candidate.push_back({centre - .5f * tangent * gw - .5f * across * gh, tangent * gw, across * gh});
			}
			return true;
		};
		if(std::abs(text.rotation) < .02f && eu4_length > 0.) fitted_name = place_eu4();
		if(solved && chord > 1.) {
			const double bend = std::clamp(r[0] / m[0], -.48 / chord, .48 / chord), slope = r[1] / m[4], offset = r[2] / m[8];
			for(size_t i = 0; i < curve.size(); ++i) {
				const double u = glm::mix(u0, u1, double(i) / (curve.size() - 1));
				const auto p = mean + u * axis + ((bend * u + slope) * u + offset) * normal;
				curve[i] = origin + glm::vec2(p);
			}
			for(float line = largest; line >= 1.5f && !fitted_name; line *= .9f) fitted_name = place(curve, line);
		}
		if(!fitted_name) {
			// A straight line along the axis through the province's deepest point.
			const auto centre = origin + glm::vec2(deepest);
			const auto direction = glm::vec2(axis);
			const auto chord_through = trace_label_chord(centre, direction, float(std::max(w, h)), inside);
			for(size_t i = 0; i < curve.size(); ++i)
				curve[i] = chord_through.center + direction * ((float(i) / (curve.size() - 1) - .5f) * chord_through.width);
			for(float line = eu4_line; line >= 1.5f && !fitted_name; line *= .9f)
				fitted_name = place(curve, line);
		}
		if(!fitted_name) return;
		for(size_t n = 0; n < candidate.size(); ++n) {
			out.ink.push_back(candidate[n]);
			out.uv.push_back(shown_glyphs[shown.first + n].uv);
		}
	}

	template<class Project, class ProvinceTexel>
	unsigned draw_province_names(preview_catalog const& catalog, Project project, ProvinceTexel province_at, glm::ivec2 map_size,
			preview_label_scene const& scene, float opacity) {
		if(!program || !uses_installed_font() || opacity < .004f) return 0;
		if(!province_layout_valid) {
			const preview_clock_profile _p("labels: province names");
			layout_province_names(catalog, province_at, map_size);
			province_layout_valid = true;
			province_cached.reset();
		}
		if(!province_cached || *province_cached != scene) {
			const preview_clock_profile _p("labels: project province names");
			province_sprites.clear();
			const glm::vec2 size(map_size);
			const auto at = [&](glm::vec2 texel) {
				const auto point = project(texel / size);
				return glm::vec2(float(point.x), float(point.y));
			};
			for(size_t n = 0; n < province_map_ink.size(); ++n) {
				const auto& quad = province_map_ink[n];
				const auto middle = quad.at(.5f, .5f);
				const auto centre = at(middle);
				if(centre.x < -64.f || centre.y < -64.f || centre.x > scene.width + 64.f || centre.y > scene.height + 64.f) continue;
				const auto along = at(middle + .5f * quad.along) - at(middle - .5f * quad.along);
				const auto down = at(middle + .5f * quad.down) - at(middle - .5f * quad.down);
				// A glyph whose ends project to opposite sides of the world's wrap (half a world from the camera) would
				// stretch across the whole screen: either edge longer than the screen marks it.
				if(glm::length(along) > float(scene.width) || glm::length(down) > float(scene.width)) continue;
				const auto corner = centre - .5f * (along + down);
				province_sprites.push_back({{2.f * corner.x / scene.width - 1.f, 1.f - 2.f * corner.y / scene.height,
					2.f * along.x / scene.width, -2.f * along.y / scene.height},
					province_map_uv[n], {2.f * down.x / scene.width, -2.f * down.y / scene.height}});
			}
			province_cached = scene;
			glBindBuffer(GL_ARRAY_BUFFER, province_buffer);
			glBufferData(GL_ARRAY_BUFFER, province_sprites.size() * sizeof(sprite), province_sprites.data(), GL_DYNAMIC_DRAW);
		}
		if(province_sprites.empty()) return 0;
		glUseProgram(program);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glUniform1i(glGetUniformLocation(program, "atlas"), 0);
		glUniform1i(glGetUniformLocation(program, "installed"), 1);
		glUniform1f(glGetUniformLocation(program, "opacity"), opacity);
		glBindVertexArray(province_vao);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(province_sprites.size()));
		glDisable(GL_BLEND);
		return 1;
	}
	size_t province_glyph_count() const { return province_sprites.size(); }
	// Provinces whose name is written on the map: painted land and the sea zones (EU4 names Bay of Biscay, Quiberon Bay
	// and the Celtic Sea with the province names at the start camera, mm_2_political).
	// EU4's province-name list (FUN_1410af270) takes every visible province, wasteland included ("THE ALPS" over the
	// Alpine wasteland at the 1444 start), and lakes, which never carry a name of their own.
	static bool named_on_map(preview_catalog const& catalog, size_t id) {
		if(id < catalog.lakes.size() && catalog.lakes[id]) return false;
		return (id < catalog.paintable_land.size() && catalog.paintable_land[id]) ||
			(id < catalog.water_province.size() && catalog.water_province[id]) || id < catalog.province_texts.size();
	}
	// A province changed hands: EU4 renames it after its new owner, so its map name is rebuilt.
	void rename_province(preview_catalog const& catalog, size_t id) {
		if(!uses_installed_font() || id >= province_runs.size() || id >= catalog.province_texts.size()) return;
		auto& run = province_runs[id];
		run = {};
		if(catalog.province_texts[id].authored && named_on_map(catalog, id))
			build_glyph_run(catalog.province_name(id), false, run, province_glyph_source);
		province_stale.push_back(id);
		province_layout_valid = false;
		province_cached.reset();
	}
	// For checking the above: every name laid out again, and the laid-out names.
	void invalidate_province_names() {
		province_layouts.clear();
		province_layout_valid = false;
		province_cached.reset();
	}
	std::span<const preview_label_ink> province_ink() const { return province_map_ink; }
	std::span<const glm::vec4> province_ink_uv() const { return province_map_uv; }

	template<class Screen, class Owner>
	void layout(preview_catalog const& catalog, Screen screen, Owner owner_at, preview_label_scene const& scene,
			preview_label_limits const* limits = nullptr) {
		placed.clear();
		ink.clear();
		sprites.clear();
		// Candidate glyph positions often round to the same pixels during one layout.
		std::array<uint64_t, 4096> owner_samples{};
		const auto sample_owner = [&](int x, int y) {
			const auto pixel = uint32_t(y) * uint32_t(scene.width) + uint32_t(x) + 1u;
			auto& entry = owner_samples[(pixel * 0x9e3779b1u) >> 20u];
			if(uint32_t(entry >> 32u) != pixel) entry = (uint64_t(pixel) << 32u) | uint32_t(owner_at(x, y));
			return uint32_t(entry);
		};
		const auto place = [&](unsigned id) {
			auto const& run = runs[id];
			auto const& entry = catalog.countries[id];
			if(run.size.cx <= 0 || (!uses_installed_font() && run.uv == glm::vec4{})) return;
			if(limits && entry.owned < limits->minimum_provinces) return;
			const unsigned required_samples = limits ? limits->owned_samples : 9u;
			const float minimum_line = limits ? limits->minimum_line : std::max(10.f, scene.dpi_font * .82f);
			const float maximum_line = limits ? limits->maximum_line
				: std::clamp(scene.height * .046f, scene.dpi_font * 1.45f, scene.dpi_font * 5.f);
			const float ordinary_line = limits ? limits->ordinary_line : std::min(maximum_line, scene.dpi_font * 1.85f);
			const float middle_y = (run.ink_y.x + run.ink_y.y) * .5f;
			const float minimum_scale = minimum_line / run.size.cy;
			const float glyph_area = uses_installed_font() ? run.ink_area : float(run.size.cx) * run.size.cy;
			// Use a loose area bound before screen fitting. Approximate tiles can omit narrow land.
			const float required_area = !scene.uniform_scale || id == scene.selected
				? 0.f : .75f * glyph_area * minimum_scale * minimum_scale;
			const float texel_area = scene.pixels_per_texel * scene.pixels_per_texel;
			const auto visible = [&](glm::vec2 point, float margin = 0.f) {
				return point.x >= -margin && point.y >= -margin && point.x < scene.width + margin && point.y < scene.height + margin;
			};
			// Straight names in map space must stand on the country's land alone; only names on its arc or route may
			// cross water.
			bool land_only = false;
			// On a whole-country arc a name crosses water freely (Aragon over the Balearic Sea); only other countries'
			// land counts against it.
			bool water_free = false;
			const auto owns = [&](glm::vec2 point) {
				if(!visible(point)) return false;
				const auto owner = sample_owner(int(point.x), int(point.y));
				return owner == id || (limits && (owner == preview_label_lake || (!land_only && owner == preview_label_water)));
			};
			const auto screen_uv = [&](glm::vec2 uv) {
				const auto point = screen(uv);
				return glm::vec2(float(point.x), float(point.y));
			};

			preview_label_record fitted{};
			const auto fit = [&](auto sample, float center, float line) {
				const float unit = line / run.size.cy;
				if(!owns(sample(center))) return false;
				candidate_ink.clear();
				const float width = unit * run.size.cx;
				const float baseline_start = center - .5f * width;
				glm::vec2 previous{};
				float turn = 0.f;
				unsigned on_land = 0, samples = 0;
				glm::vec2 lo(std::numeric_limits<float>::max()), hi(std::numeric_limits<float>::lowest());
				const auto check = [&](glm::vec4 box) {
					const float x = baseline_start + (box.x + box.z) * .5f * unit;
					const float radius = std::max(3.f, .48f * unit * (box.z - box.x));
					const auto center_point = sample(x);
					if(!owns(center_point)) return false;
					const auto tangent = sample(x + radius) - sample(x - radius);
					const auto length = glm::length(tangent);
					if(length < .01f) return false;
					const auto forward = tangent / length;
					if(!candidate_ink.empty() && glm::dot(previous, forward) < .79f) return false;
					if(!candidate_ink.empty()) turn += std::acos(std::clamp(glm::dot(previous, forward), -1.f, 1.f));
					previous = forward;
					const glm::vec2 down{-forward.y, forward.x};
					const preview_label_ink shape{center_point + down * ((box.y - middle_y) * unit) -
						forward * ((box.z - box.x) * unit * .5f), forward * ((box.z - box.x) * unit),
						down * ((box.w - box.y) * unit)};
					unsigned outside = 0, grounded = 0;
					for(float u : {0.f, .5f, 1.f}) for(float v : {0.f, .5f, 1.f}) {
						const auto point = shape.at(u, v);
						if(!owns(point) && ((u == .5f && v == .5f) || ++outside > 9u - required_samples)) return false;
						if(limits && visible(point)) {
							const auto owner = sample_owner(int(point.x), int(point.y));
							grounded += owner == id || owner == preview_label_lake;
						}
						lo = glm::min(lo, point);
						hi = glm::max(hi, point);
					}
					// Every letter keeps a footing on the country's land (three of its nine samples).
					if(limits && !water_free && grounded < 3) return false;
					on_land += grounded;
					samples += 9;
					candidate_ink.push_back(shape);
					return true;
				};

				if(uses_installed_font()) {
					for(auto n = run.first; n < run.last; ++n) if(!check(glyphs[n].screen)) return false;
				} else if(!check({0.f, 0.f, float(run.size.cx), float(run.size.cy)})) {
					return false;
				}
				if(turn > 2.05f) return false;
				// Sea does not count against a name, but 70% of all its letter samples stand on the country's land or
				// lakes, so a name crosses a gulf without drifting out to sea (Norway along its coast).
				if(limits && !water_free && on_land * 10 < samples * 7) return false;

				const RECT bounds{LONG(std::floor(lo.x)), LONG(std::floor(lo.y)),
					LONG(std::ceil(hi.x)), LONG(std::ceil(hi.y))};
				for(const auto& previous_record : placed) {
					const auto& r = previous_record.bounds;
					if(bounds.right + 2 <= r.left || r.right + 2 <= bounds.left ||
							bounds.top >= r.bottom + 2 || r.top >= bounds.bottom + 2) continue;
					for(const auto& candidate : candidate_ink)
						for(auto n = previous_record.first; n < previous_record.last; ++n)
							if(label_ink_overlap(candidate, ink[n])) return false;
				}
				fitted = {id, 0, 0, bounds, line, turn * 57.2957795f};
				fitted_ink.swap(candidate_ink);
				return true;
			};

			const auto submit = [&] {
				fitted.first = uint32_t(ink.size());
				ink.insert(ink.end(), fitted_ink.begin(), fitted_ink.end());
				fitted.last = uint32_t(ink.size());
				placed.push_back(fitted);
				for(size_t i = 0; i < fitted_ink.size(); ++i) {
					const auto& quad = fitted_ink[i];
					const auto uv = uses_installed_font() ? glyphs[run.first + i].uv : run.uv;
					sprites.push_back({{2.f * quad.corner.x / scene.width - 1.f, 1.f - 2.f * quad.corner.y / scene.height,
						2.f * quad.along.x / scene.width, -2.f * quad.along.y / scene.height},
						uv, {2.f * quad.down.x / scene.width, -2.f * quad.down.y / scene.height}});
				}
			};

			const auto try_wider_chord = [&](glm::vec2 center, glm::vec2 axis) {
				// Prefer the fitted path unless the alternate baseline makes a visibly larger name.
				const float minimum = fitted.line_pixels * 1.125f;
				if(minimum >= maximum_line) return false;
				const float width_per_line = float(run.size.cx) / run.size.cy;
				const auto chord = trace_label_chord(center, axis, .5f * maximum_line * width_per_line, owns);
				const float upper = std::min(maximum_line, .87f * (chord.width - 2.f) / width_per_line);
				if(upper < minimum) return false;
				const auto sample = [&](float t) { return chord.center + axis * t; };
				for(float line : {upper, .5f * (upper + minimum), minimum}) if(fit(sample, 0.f, line)) return true;
				return false;
			};

			const auto fit_straight = [&](glm::vec2 center) {
				if(!owns(center)) return false;
				constexpr std::array<glm::vec2, 6> axes{{{1.f, 0.f}, {.8660254f, -.5f}, {.8660254f, .5f},
					{.42261826f, -.9063078f}, {.42261826f, .9063078f}, {0.f, -1.f}}};
				const auto steps = limits ? std::initializer_list<float>{1.f, .82f, .62f, .45f, minimum_line / ordinary_line}
					: std::initializer_list<float>{1.f, .82f, .62f, minimum_line / ordinary_line};
				for(float factor : steps) for(const auto axis : axes) {
					const auto sample = [&](float t) { return center + axis * t; };
					if(fit(sample, 0.f, std::max(minimum_line, ordinary_line * factor))) return true;
				}
				return false;
			};

			bool can_fit = entry.first_path == entry.last_path;
			for(auto path_index = entry.first_path; path_index < entry.last_path; ++path_index) {
				const auto& region = catalog.label_paths[path_index];
				if(region.land_texels * texel_area < required_area) continue;
				can_fit = true;
				const auto nodes = std::span<const glm::vec2>(catalog.label_points).subspan(region.first_point, region.point_count);
				std::array<glm::vec2, 32> projected{};
				std::array<float, 32> arc{};
				unsigned count = 0;
				const auto interior = screen_uv(region.interior);
				const auto submit_region = [&] {
					// The map-space layout keeps each name on its arc, as EU4 does, instead of trading it for a straight chord.
					if(!limits && uses_installed_font() && scene.uniform_scale && scene.displacement == 0.f && count >= 2) {
						const auto middle = projected[count / 2];
						const auto direction = projected[count - 1] - projected[0];
						const bool second_center = glm::distance(interior, middle) >= 12.f;
						const bool nearly_horizontal = std::abs(direction.y) < .5f * std::abs(direction.x);
						const auto baseline = fitted_ink.back().at(.5f, .5f) - fitted_ink.front().at(.5f, .5f);
						const bool steep_baseline = std::abs(baseline.y) > 1.75f * std::abs(baseline.x);
						// Keep the direction of an established steep label or a prominent angled label.
						bool horizontal = false;
						// EU4 runs map names along the territory, so the map-space layout keeps the route's direction.
						if(!limits && !steep_baseline && (nearly_horizontal || fitted.line_pixels < .5f * maximum_line)) {
							horizontal = try_wider_chord(interior, {1.f, 0.f});
							if(second_center && try_wider_chord(middle, {1.f, 0.f})) horizontal = true;
						}
						if(!horizontal && glm::length(direction) >= 2.f && std::abs(direction.y) >= .25f * std::abs(direction.x)) {
							auto axis = glm::normalize(direction);
							if(std::abs(axis.x) > .17f * std::abs(axis.y) ? axis.x < 0.f : axis.y > 0.f) axis = -axis;
							try_wider_chord(interior, axis);
							if(second_center) try_wider_chord(middle, axis);
						}
					}
					submit();
				};
				// EU4 sets each name on one smooth arc. The stretch of route under the name is replaced by its
				// least-squares quadratic in the chord frame, with the bow held to 8.5% of the chord, the strongest in the live Baltic view (Kazan).
				std::array<glm::vec2, 65> bent{};
				std::array<float, 65> bent_arc{};
				const auto fit_arc = [&](auto const& route, float at, float half, float line) {
					constexpr unsigned samples = 16;
					const float pad = .06f * half, from = at - half - pad, to = at + half + pad;
					std::array<glm::vec2, samples + 1> points{};
					for(unsigned i = 0; i <= samples; ++i) points[i] = route(glm::mix(from, to, float(i) / samples));
					const auto origin = points.front(), chord = points.back() - origin;
					const float chord_length = glm::length(chord);
					if(chord_length < 1.f) return false;
					const auto forward = chord / chord_length;
					const glm::vec2 side{-forward.y, forward.x};
					std::array<double, 9> m{};
					std::array<double, 3> r{};
					for(const auto& point : points) {
						const double u = glm::dot(point - origin, forward) / chord_length, v = glm::dot(point - origin, side);
						const std::array<double, 3> basis{u * u, u, 1.};
						for(unsigned i = 0; i < 3; ++i) {
							r[i] += basis[i] * v;
							for(unsigned j = 0; j < 3; ++j) m[i * 3 + j] += basis[i] * basis[j];
						}
					}
					for(unsigned c = 0; c < 3; ++c) {
						unsigned pivot = c;
						for(unsigned k = c + 1; k < 3; ++k) if(std::abs(m[k * 3 + c]) > std::abs(m[pivot * 3 + c])) pivot = k;
						if(std::abs(m[pivot * 3 + c]) < 1e-9) return false;
						for(unsigned j = 0; j < 3; ++j) std::swap(m[c * 3 + j], m[pivot * 3 + j]);
						std::swap(r[c], r[pivot]);
						for(unsigned k = 0; k < 3; ++k) if(k != c) {
							const double f = m[k * 3 + c] / m[c * 3 + c];
							for(unsigned j = 0; j < 3; ++j) m[k * 3 + j] -= f * m[c * 3 + j];
							r[k] -= f * r[c];
						}
					}
					// v = a u^2 + b u + c; the sagitta over u in [0, 1] is a / 4.
					const double limit = 4. * .085 * chord_length;
					const double a = std::clamp(r[0] / m[0], -limit, limit), b = r[1] / m[4], c = r[2] / m[8];
					for(unsigned i = 0; i < bent.size(); ++i) {
						const double u = double(i) / (bent.size() - 1);
						bent[i] = origin + forward * float(u * chord_length) + side * float((a * u + b) * u + c);
						bent_arc[i] = i ? bent_arc[i - 1] + glm::length(bent[i] - bent[i - 1]) : 0.f;
					}
					const float total = bent_arc.back();
					const auto on_arc = [&](float t) {
						const auto nearest = std::clamp(t, 0.f, total);
						const auto it = std::lower_bound(bent_arc.begin() + 1, bent_arc.end(), nearest);
						const auto n = std::min<size_t>(bent.size() - 1, size_t(it - bent_arc.begin()));
						const float u = (nearest - bent_arc[n - 1]) / std::max(bent_arc[n] - bent_arc[n - 1], .0001f);
						return glm::mix(bent[n - 1], bent[n], u);
					};
					return fit(on_arc, .5f * total, line);
				};
				const auto fit_curve = [&]() {
					if(count < 2 || !uses_installed_font()) return false;
					const auto direction = projected[count - 1] - projected[0];
					const bool reversed = std::abs(direction.x) > .17f * std::abs(direction.y) ? direction.x < 0.f : direction.y > 0.f;
					if(reversed) std::reverse(projected.begin(), projected.begin() + count);
					for(unsigned i = 1; i < count; ++i)
						arc[i] = arc[i - 1] + glm::length(projected[i] - projected[i - 1]);
					const float length = arc[count - 1];
					const bool whole = limits && region.whole_country;
					// A whole-country name is no taller than the territory's width allows, and centred where its land lies.
					const float cap = whole ? std::min(maximum_line, region.max_line) : maximum_line;
					const float ideal = std::min(cap, .87f * length * run.size.cy / run.size.cx);
					if(ideal < minimum_line) return false;

					const auto sample = [&](float t) {
						const auto nearest = std::clamp(t, 0.f, length);
						const auto it = std::lower_bound(arc.begin() + 1, arc.begin() + count, nearest);
						const unsigned n = std::min(count - 1, unsigned(it - arc.begin()));
						const float u = (nearest - arc[n - 1]) / (arc[n] - arc[n - 1]);
						return glm::mix(projected[n - 1], projected[n], u);
					};
					const auto factors = limits ? std::initializer_list<float>{1.f, .9f, .8f, .7f, .6f, .5f}
						: std::initializer_list<float>{1.f, .82f, .68f};
					if(whole) {
						const float share = reversed ? 1.f - region.centre_share : region.centre_share;
						water_free = true;
						for(float factor : factors) {
							const auto line = std::max(minimum_line, ideal * factor);
							const float half = .5f * line * run.size.cx / run.size.cy;
							for(const float offset : {0.f, -.08f, .08f, -.16f, .16f}) {
								const auto at = std::clamp((share + offset) * length, half + 1.f, length - half - 1.f);
								if(at - half < 1.f || at + half > length - 1.f) continue;
								if(fit_arc(sample, at, half, line)) { water_free = false; return true; }
							}
						}
						water_free = false;
						return false;
					}
					for(float factor : factors) {
						const auto line = std::max(minimum_line, ideal * factor);
						const float half = .5f * line * run.size.cx / run.size.cy;
						for(const float center : {.50f, .40f, .60f, .30f, .70f}) {
							const auto at = center * length;
							if(at - half < 1.f || at + half > length - 1.f) continue;
							if(limits ? fit_arc(sample, at, half, line) : fit(sample, at, line)) return true;
						}
					}
					return false;
				};
				for(const auto uv : nodes) {
					const auto point = screen_uv(uv);
					if(!visible(point, 48.f) || (count && std::abs(projected[count - 1].x - point.x) > scene.width * .55f)) {
						if(fit_curve()) { submit_region(); return; }
						count = 0;
						if(!visible(point, 48.f)) continue;
					}
					if(count && glm::distance(projected[count - 1], point) < .75f) continue;
					projected[count++] = point;
				}
				// A name too long for its land is left out, as EU4 leaves out the Papal State's: a straight placement in map
				// space may not cross water, so it cannot hang out over the sea.
				const auto fit_straight_on_land = [&](glm::vec2 at) {
					land_only = limits != nullptr;
					const bool placed = fit_straight(at);
					land_only = false;
					return placed;
				};
				if(fit_curve() || fit_straight_on_land(interior) || (count && fit_straight_on_land(projected[count / 2]))) {
					submit_region();
					return;
				}
			}
			if(!can_fit || limits) return;
			if((entry.has_label_anchor && fit_straight(screen_uv(entry.label_anchor))) ||
					(entry.capital && fit_straight(screen_uv(entry.position)))) submit();
		};
		if(scene.selected && scene.selected < runs.size()) place(scene.selected);
		for(const auto id : order) if(id != scene.selected) place(id);
	}

	// Lay every name out in map texels: a flat overhead "screen" one pixel per texel, sampled from the ownership raster.
	template<class OwnerTexel>
	void layout_map(preview_catalog const& catalog, OwnerTexel owner_texel, glm::ivec2 map_size) {
		preview_label_scene flat{};
		flat.width = map_size.x;
		flat.height = map_size.y;
		flat.pixels_per_texel = 1.f;
		flat.uniform_scale = true;
		// EU4 names a detached territory only with at least NGraphics.MIN_PROVINCES_FOR_NAME_ON_MAP provinces
		// (DAT_14233ea70, registered in FUN_14048c940 and read by FUN_1410a9be0's country-name mode).
		auto limits = preview_map_label_limits;
		limits.minimum_provinces = unsigned(std::max(0, catalog.defines.get_int("NGraphics.MIN_PROVINCES_FOR_NAME_ON_MAP", 2)));
		layout(catalog, [&](glm::vec2 uv) { return uv * glm::vec2(map_size); },
			[&](int x, int y) { return owner_texel(x, y); }, flat, &limits);
		map_placed.swap(placed);
		map_ink.swap(ink);
		placed.clear();
		ink.clear();
		sprites.clear();
	}

	// Project the map-space glyph quads through the current camera. Each glyph stays a parallelogram: its corner
	// and the ends of its two edges are projected, which holds at the tilt and glyph sizes the preview uses.
	template<class Project>
	void project_layout(Project project, glm::vec2 map_size, preview_label_scene const& scene) {
		placed.clear();
		ink.clear();
		sprites.clear();
		const auto at = [&](glm::vec2 texel) {
			const auto point = project(texel / map_size);
			return glm::vec2(float(point.x), float(point.y));
		};
		for(const auto& source : map_placed) {
			const auto& run = runs[source.country];
			auto record = source;
			record.first = uint32_t(ink.size());
			glm::vec2 lo(std::numeric_limits<float>::max()), hi(std::numeric_limits<float>::lowest());
			bool torn = false; // a glyph split by the world's wrap (see draw_province_names)
			for(auto n = source.first; n < source.last; ++n) {
				// Edges are taken symmetrically about the glyph centre, which keeps the parallelogram closest to the true
				// projection where terrain relief bends the map.
				const auto& quad = map_ink[n];
				const auto middle = quad.at(.5f, .5f);
				const auto along = at(middle + .5f * quad.along) - at(middle - .5f * quad.along);
				const auto down = at(middle + .5f * quad.down) - at(middle - .5f * quad.down);
				if(glm::length(along) > float(scene.width) || glm::length(down) > float(scene.width)) torn = true;
				const preview_label_ink shape{at(middle) - .5f * (along + down), along, down};
				for(float u : {0.f, 1.f}) for(float v : {0.f, 1.f}) {
					lo = glm::min(lo, shape.at(u, v));
					hi = glm::max(hi, shape.at(u, v));
				}
				ink.push_back(shape);
			}
			// A name wrapped to the far side of the world, or entirely outside the viewport, is not drawn.
			const float span = glm::length(hi - lo), expected = glm::length(at(map_ink[source.first].corner + map_ink[source.first].along)
				- at(map_ink[source.first].corner)) * float(source.last - source.first) * 3.f + 64.f;
			if(torn || source.last == source.first || hi.x < 0.f || hi.y < 0.f || lo.x > scene.width || lo.y > scene.height || span > expected) {
				ink.resize(record.first);
				continue;
			}
			record.last = uint32_t(ink.size());
			record.bounds = {LONG(std::floor(lo.x)), LONG(std::floor(lo.y)), LONG(std::ceil(hi.x)), LONG(std::ceil(hi.y))};
			const auto& first = map_ink[source.first];
			record.line_pixels = source.line_pixels * glm::length(ink[record.first].along) / std::max(glm::length(first.along), .0001f);
			placed.push_back(record);
			for(auto n = record.first; n < record.last; ++n) {
				const auto& quad = ink[n];
				const auto uv = uses_installed_font() ? glyphs[run.first + (n - record.first)].uv : run.uv;
				sprites.push_back({{2.f * quad.corner.x / scene.width - 1.f, 1.f - 2.f * quad.corner.y / scene.height,
					2.f * quad.along.x / scene.width, -2.f * quad.along.y / scene.height},
					uv, {2.f * quad.down.x / scene.width, -2.f * quad.down.y / scene.height}});
			}
		}
	}

	template<class Project, class OwnerTexel>
	unsigned draw(preview_catalog const& catalog, Project project, OwnerTexel owner_texel, glm::ivec2 map_size,
			preview_label_scene const& scene, float opacity = 1.f) {
		if(!program) return 0;
		if(!map_layout_valid) {
			const preview_clock_profile _p("labels: country names");
			const auto began = std::chrono::steady_clock::now();
			layout_map(catalog, owner_texel, map_size);
			layout_milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
			++layout_count;
			map_layout_valid = true;
			cached.reset();
		}
		if(!cached || *cached != scene) {
			const preview_clock_profile _p("labels: project country names");
			project_layout(project, glm::vec2(map_size), scene);
			cached = scene;
			glBindBuffer(GL_ARRAY_BUFFER, buffer);
			glBufferData(GL_ARRAY_BUFFER, sprites.size() * sizeof(sprite), sprites.data(), GL_DYNAMIC_DRAW);
		}
		if(opacity < .004f) return 0;
		if(sprites.empty()) return 0;
		glUseProgram(program);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glUniform1i(glGetUniformLocation(program, "atlas"), 0);
		glUniform1i(glGetUniformLocation(program, "installed"), uses_installed_font());
		glUniform1f(glGetUniformLocation(program, "opacity"), opacity);
		glBindVertexArray(vao);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(sprites.size()));
		glDisable(GL_BLEND);
		return 1;
	}
};
}
}
