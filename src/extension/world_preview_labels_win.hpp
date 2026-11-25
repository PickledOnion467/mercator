#pragma once

namespace extension {
namespace {
class preview_labels {
	struct glyph_run {
		SIZE size{};
		glm::vec4 uv{};
		size_t first = 0, last = 0;
	};
	struct sprite {
		glm::vec4 screen, uv;
		glm::vec2 y_axis{};
	};
	std::vector<glyph_run> runs;
	std::vector<unsigned> order;
	std::vector<sprite> sprites, glyphs;
	std::vector<RECT> occupied;
	GLuint texture = 0, program = 0, vao = 0, buffer = 0;
	int installed_line_height = 0;

	template<class Load>
	bool initialize_installed(preview_catalog const& catalog, Load load) {
		const auto root = catalog.root / L"gfx" / L"fonts";
		std::ifstream font(root / L"Mapfont.fnt");
		if(!font) return false;
		struct metric { int x, y, w, h, left, top, advance; };
		std::array<metric, 256> metrics{};
		std::vector<int8_t> kern(256 * 256);
		int atlas_w = 0, atlas_h = 0, line_height = 0;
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
		texture = load(root / L"Mapfont.dds", width, height);
		if(!texture || width != uint32_t(atlas_w) || height != uint32_t(atlas_h)) {
			glDeleteTextures(1, &texture);
			texture = 0;
			return false;
		}
		installed_line_height = line_height;
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			auto const& entry = catalog.countries[i];
			if((!entry.capital && !entry.has_label_anchor) || entry.name.empty()) continue;
			auto uppercase = entry.name;
			CharUpperBuffW(uppercase.data(), DWORD(uppercase.size()));
			std::string narrow(uppercase.size(), '?');
			const auto size = WideCharToMultiByte(1252, WC_NO_BEST_FIT_CHARS, uppercase.data(), int(uppercase.size()),
				narrow.data(), int(narrow.size()), "?", nullptr);
			if(size <= 0) continue;
			auto& run = runs[i];
			run.first = glyphs.size();
			int x = 0, lo = 0, hi = 0, previous = 0;
			for(int j = 0; j < size; ++j) {
				unsigned id = static_cast<unsigned char>(narrow[j]);
				if(!metrics[id].advance) id = '?';
				const auto& m = metrics[id];
				if(previous) x += kern[previous * 256 + id] + line_height / 13;
				if(m.w && m.h) {
					const int left = x + m.left;
					lo = std::min(lo, left);
					hi = std::max(hi, left + m.w);
					glyphs.push_back({{left, m.top, left + m.w, m.top + m.h},
						{float(m.x) / atlas_w, float(m.y) / atlas_h, float(m.x + m.w) / atlas_w, float(m.y + m.h) / atlas_h}});
				}
				x += m.advance;
				previous = int(id);
			}
			run.last = glyphs.size();
			if(run.first == run.last) continue;
			for(auto n = run.first; n < run.last; ++n) {
				glyphs[n].screen.x -= float(lo);
				glyphs[n].screen.z -= float(lo);
			}
			run.size = {std::max(x, hi) - lo, line_height};
			order.push_back(i);
		}
		return true;
	}

	bool initialize_fallback(preview_catalog const& catalog) {
		constexpr LONG atlas_width = 2048, line_height = 32, padding = 3;
		std::vector<POINT> offsets(catalog.countries.size());


		const auto dc = CreateCompatibleDC(nullptr);
		if(!dc) return false;
		const auto font = CreateFontW(-24, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
		if(!font) { DeleteDC(dc); return false; }
		const auto previous_font = SelectObject(dc, font);
		LONG x = padding, y = padding;
		for(unsigned i = 1; i < catalog.countries.size(); ++i) {
			auto const& entry = catalog.countries[i];
			if((!entry.capital && !entry.has_label_anchor) || entry.name.empty()) continue;
			auto& run = runs[i];
			if(!GetTextExtentPoint32W(dc, entry.name.c_str(), int(entry.name.size()), &run.size) ||
					run.size.cx + 2 * padding >= atlas_width || run.size.cy > line_height)
				continue;
			if(x + run.size.cx + padding >= atlas_width) {
				x = padding;
				y += line_height + padding * 2;
			}
			offsets[i] = {x, y};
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
	}

	bool uses_installed_font() const { return installed_line_height != 0; }

	template<class Load>
	bool initialize(preview_catalog const& catalog, Load load) {
		runs.resize(catalog.countries.size());
		order.reserve(catalog.countries.size());
		if(!initialize_installed(catalog, load) && !initialize_fallback(catalog)) return false;
		std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
			return catalog.countries[a].owned > catalog.countries[b].owned;
		});
		sprites.reserve(uses_installed_font() ? glyphs.size() : order.size());
		occupied.reserve(order.size());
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
in vec2 uv;
out vec4 frag_color;
void main() {
	if(installed) {
		vec4 letter = texture(atlas, uv);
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
	frag_color = vec4(mix(vec3(0.07, 0.08, 0.09), vec3(0.99, 0.97, 0.90), glyph / alpha), alpha);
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
		return true;
	}

	template<class Screen, class Owner>
	unsigned draw(preview_catalog const& catalog, Screen screen, Owner owner_at, int width, int height, int scale,
			float zoom, unsigned selected) {
		if(!program) return 0;
		occupied.clear();
		sprites.clear();
		const auto place = [&](unsigned id) {
			auto const& run = runs[id];
			if(run.size.cx <= 0 || (!uses_installed_font() && run.uv == glm::vec4{})) return;
			auto const& entry = catalog.countries[id];
			const int font = MulDiv(scale, int(std::clamp(91.f + 7.f * std::log2(std::max(zoom, 1.f)), 91.f, 133.f)), 100);
			const float unit = uses_installed_font() ? 1.65f * font / installed_line_height : float(font) / 24.f;
			const glm::vec2 size{run.size.cx * unit, run.size.cy * unit};
			struct placement { glm::vec2 center, axis; float scale; RECT box{}; };
			const auto normal = [](glm::vec2 axis) { return glm::vec2{-axis.y, axis.x}; };
			const auto move = [&](placement const& p, glm::vec2 offset) {
				return p.center + p.scale * (p.axis * offset.x + normal(p.axis) * offset.y);
			};
			const auto test = [&](placement& p) {
				const auto radius = p.scale * (glm::abs(p.axis) * size.x + glm::abs(normal(p.axis)) * size.y) * .5f;
				p.box = {LONG(std::floor(p.center.x - radius.x)), LONG(std::floor(p.center.y - radius.y)),
					LONG(std::ceil(p.center.x + radius.x)), LONG(std::ceil(p.center.y + radius.y))};
				if(p.box.left < 0 || p.box.right > width || p.box.top < 0 || p.box.bottom > height) return false;
				return std::none_of(occupied.begin(), occupied.end(), [&](RECT const& previous) {
					return p.box.left < previous.right + 6 && p.box.right + 6 > previous.left &&
						p.box.top < previous.bottom + 2 && p.box.bottom + 2 > previous.top;
				});
			};
			const auto emit = [&](placement const& p) {
				occupied.push_back(p.box);
				const auto add = [&](glm::vec4 box, glm::vec4 uv) {
					const auto corner = move(p, glm::vec2(box.x, box.y) - size * .5f);
					const auto x = p.axis * ((box.z - box.x) * p.scale);
					const auto y = normal(p.axis) * ((box.w - box.y) * p.scale);
					sprites.push_back({{2.f * corner.x / width - 1.f, 1.f - 2.f * corner.y / height,
						2.f * x.x / width, -2.f * x.y / height}, uv, {2.f * y.x / width, -2.f * y.y / height}});
				};
				if(uses_installed_font()) {
					for(auto n = run.first; n < run.last; ++n) add(unit * glyphs[n].screen, glyphs[n].uv);
				} else add({0.f, 0.f, size.x, size.y}, run.uv);
			};

			if(entry.capital && id == selected) {
				const auto at = screen(entry.position);
				const float gap = font / 2.f + 4.f;
				for(const auto offset : {glm::vec2{0.f, size.y / 2 + gap}, glm::vec2{0.f, -size.y / 2 - gap},
						glm::vec2{size.x / 2 + gap, 0.f}, glm::vec2{-size.x / 2 - gap, 0.f}}) {
					placement p{{at.x + offset.x, at.y + offset.y}, {1.f, 0.f}, 1.f};
					if(test(p)) { emit(p); return; }
				}
			}
			// A land anchor can still be beside a border. Score the actual baseline against the ownership raster.
			constexpr std::array<glm::vec2, 5> axes{{{1.f, 0.f}, {.866f, -.5f}, {.866f, .5f},
				{.4226f, -.9063f}, {.4226f, .9063f}}};
			const auto fit = [&](glm::vec2 location) {
				const auto at = screen(location);
				if(at.x < 0 || at.x >= width || at.y < 0 || at.y >= height) return false;
				std::optional<placement> best;
				int best_score = 0;
				for(float factor : {1.f, .76f}) for(const auto axis : axes) {
					placement p{{at.x, at.y}, axis, factor};
					if(!test(p)) continue;
					int land = 0;
					for(int sample = -2; sample <= 2; ++sample) {
						const auto where = move(p, {size.x * float(sample) * .21f, 0.f});
						land += owner_at(int(where.x), int(where.y)) == id ? 1 : 0;
					}
					if(land < 3) continue;
					const int score = land * 4 + (factor == 1.f ? 2 : 0) + (axis.y == 0.f ? 1 : 0);
					if(score > best_score) { best = p; best_score = score; }
					if(score == 23) break;
				}
				if(!best) return false;
				emit(*best);
				return true;
			};
			if(entry.has_label_anchor && fit(entry.label_anchor)) return;
			if(entry.capital) fit(entry.position);
		};
		if(selected) place(selected);
		const unsigned minimum = zoom < 1.5f ? 22 : zoom < 3.f ? 10 : zoom < 6.f ? 4 : 1;
		for(const auto id : order) {
			if(catalog.countries[id].owned < minimum) break;
			if(id != selected) place(id);
		}
		if(sprites.empty()) return 0;
		glUseProgram(program);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glUniform1i(glGetUniformLocation(program, "atlas"), 0);
		glUniform1i(glGetUniformLocation(program, "installed"), uses_installed_font());
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, buffer);
		glBufferData(GL_ARRAY_BUFFER, sprites.size() * sizeof(sprite), sprites.data(), GL_STREAM_DRAW);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(sprites.size()));
		glDisable(GL_BLEND);
		return 1;
	}
};
}
}
