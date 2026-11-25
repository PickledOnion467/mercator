#pragma once

namespace extension {
namespace {
class preview_labels {
	struct glyph_run {
		SIZE size{};
		glm::vec4 uv{};
	};
	struct sprite {
		glm::vec4 screen, uv;
	};
	std::vector<glyph_run> runs;
	std::vector<unsigned> order;
	std::vector<sprite> sprites;
	std::vector<RECT> occupied;
	GLuint texture = 0, program = 0, vao = 0, buffer = 0;

public:
	void release() {
		glDeleteTextures(1, &texture);
		glDeleteProgram(program);
		glDeleteVertexArrays(1, &vao);
		glDeleteBuffers(1, &buffer);
	}

	bool initialize(preview_catalog const& catalog) {
		constexpr LONG atlas_width = 2048, line_height = 32, padding = 3;
		runs.resize(catalog.countries.size());
		order.reserve(catalog.countries.size());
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

		std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) {
			return catalog.countries[a].owned > catalog.countries[b].owned;
		});
		sprites.reserve(order.size());
		occupied.reserve(order.size());
		constexpr char vertex[] = R"GLSL(
layout(location=0) in vec4 box;
layout(location=1) in vec4 glyphs;
out vec2 uv;
void main() {
	vec2 corner = vec2(gl_VertexID % 2, gl_VertexID / 2);
	gl_Position = vec4(mix(box.xy, box.zw, corner), 0.0, 1.0);
	uv = mix(glyphs.xy, glyphs.zw, corner);
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
uniform sampler2D atlas;
in vec2 uv;
out vec4 frag_color;
void main() {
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
		for(GLuint attribute : {0u, 1u}) {
			glEnableVertexAttribArray(attribute);
			glVertexAttribDivisor(attribute, 1);
		}
		return true;
	}

	template<class Screen>
	void draw(preview_catalog const& catalog, Screen screen, int width, int height, int scale, float zoom, unsigned selected) {
		if(!program) return;
		occupied.clear();
		sprites.clear();
		const auto place = [&](unsigned id) {
			auto const& run = runs[id];
			if(run.uv == glm::vec4{}) return;
			auto const& entry = catalog.countries[id];
			const int font = MulDiv(scale, int(std::clamp(91.f + 7.f * std::log2(std::max(zoom, 1.f)), 91.f, 133.f)), 100);
			const auto w = MulDiv(run.size.cx, font, 24), h = MulDiv(run.size.cy, font, 24);
			const auto locators = [&](glm::vec2 location, bool capital) {
				const auto at = screen(location);
				if(at.x < 0 || at.x >= width || at.y < 0 || at.y >= height) return false;
				const auto gap = capital ? font / 2 + 4 : 2;
				const std::array<POINT, 4> anchors{{{at.x - w / 2, at.y + gap}, {at.x - w / 2, at.y - gap - h},
					{at.x + gap, at.y - h / 2}, {at.x - gap - w, at.y - h / 2}}};
				for(const auto origin : anchors) {
					const RECT box{origin.x, origin.y, origin.x + w, origin.y + h};
					if(box.left < 0 || box.right > width || box.top < 0 || box.bottom > height) continue;
					if(std::any_of(occupied.begin(), occupied.end(), [&](RECT const& previous) {
						return box.left < previous.right + 6 && box.right + 6 > previous.left &&
							box.top < previous.bottom + 2 && box.bottom + 2 > previous.top;
					})) continue;
					occupied.push_back(box);
					sprites.push_back({{2.f * box.left / width - 1.f, 1.f - 2.f * box.top / height,
						2.f * box.right / width - 1.f, 1.f - 2.f * box.bottom / height}, run.uv});
					return true;
				}
				return false;
			};
			const bool capital_first = entry.capital && (id == selected || zoom >= 5.5f || !entry.has_label_anchor);
			if(capital_first && locators(entry.position, true)) return;
			if(entry.has_label_anchor && locators(entry.label_anchor, false)) return;
			if(!capital_first && entry.capital) locators(entry.position, true);
		};
		if(selected) place(selected);
		const unsigned minimum = zoom < 1.5f ? 22 : zoom < 3.f ? 10 : zoom < 6.f ? 4 : 1;
		for(const auto id : order) {
			if(catalog.countries[id].owned < minimum) break;
			if(id != selected) place(id);
		}
		if(sprites.empty()) return;
		glUseProgram(program);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);
		glUniform1i(glGetUniformLocation(program, "atlas"), 0);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, buffer);
		glBufferData(GL_ARRAY_BUFFER, sprites.size() * sizeof(sprite), sprites.data(), GL_STREAM_DRAW);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(sprites.size()));
		glDisable(GL_BLEND);
	}
};
}
}
