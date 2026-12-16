#pragma once

namespace extension {
namespace {
// EU4's trade-route arrows (the "traderoute" map object, gfx/FX/traderoute.shader).
//
// Geometry, as eu4.exe builds it:
//  - FUN_1410afa70 makes one route per node link with a control list.
//  - FUN_1413f6220 builds its point list: a start guard, the source node's trade position, the link's control points,
//    the destination node's trade position, and an end guard. Each guard is node + 0.25 (DAT_141dc1548) x (node - the
//    nearest control point). Each point's x moves by the map width while it lies more than half a map width from the
//    previous point. Heights are heightmap code x 0.2 (DAT_141dc1540), at least sea level 19 (DAT_141dc1840).
//  - FUN_1413f9ce0 runs a Catmull-Rom curve (FUN_141094f10) over every segment from the source node to the destination
//    node. It samples t = k / 20 (DAT_141dc1844), 20 samples a segment and 21 on the last, and takes the direction to the
//    sample at t + 0.05 (DAT_141dc151c). Each sample emits two vertices on the curve point. Their tangent is
//    +side and -side (the second negated by XOR with -0.0, DAT_141dc2690), where side = normalize(cross(direction, up)).
//    From the second segment on, side is averaged with the previous sample's (x 0.5, DAT_141d99d94) and renormalised.
//    Texture u is the path length so far (the sum of those direction lengths); v is 0 on the + vertex and 1 on the -.
//    The total goes to route +0x70.
//  - The renderer FUN_1413f9520 sets vInfo = (route +0x70, route +0x74, map +0x100). The constructor FUN_1413ffbe0
//    sets +0x74 to 1.5, and nothing else stores to it. vInfo.z (map +0x100) is not traced; 1 is used.
class preview_trade_routes {
public:
	struct vertex { float x, y, u, v, side_x, side_y, length; };
	static constexpr float route_width = 1.5f;        // route +0x74 (FUN_1413ffbe0)
	static constexpr float guard_scale = .25f;        // DAT_141dc1548
	static constexpr float height_scale = .2f;        // DAT_141dc1540
	static constexpr float sea_level = 19.f;          // DAT_141dc1840
	static constexpr int samples_per_segment = 20;    // DAT_141dc1844
	static constexpr float direction_step = .05f;     // DAT_141dc151c

	GLuint program = 0, vao = 0, vbo = 0, diffuse = 0, normal = 0, dashes = 0;
	GLsizei vertices = 0;

	~preview_trade_routes() {
		if(vbo) glDeleteBuffers(1, &vbo);
		if(vao) glDeleteVertexArrays(1, &vao);
		if(program) glDeleteProgram(program);
		if(diffuse) glDeleteTextures(1, &diffuse);
		if(normal) glDeleteTextures(1, &normal);
		if(dashes) glDeleteTextures(1, &dashes);
	}

	static glm::vec3 catmull_rom(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, float t) {
		const float t2 = t * t, t3 = t2 * t;
		return .5f * ((-t + 2.f * t2 - t3) * a + (2.f - 5.f * t2 + 3.f * t3) * b + (t + 4.f * t2 - 3.f * t3) * c + (t3 - t2) * d);
	}

	// A map position's height as EU4 lifts route points: heightmap code x 0.2, at least sea level (FUN_1413f6220).
	static float lift_height(glm::vec2 p, std::span<const uint8_t> heights, unsigned width, unsigned height) {
		if(heights.size() < size_t(width) * height || !width || !height) return sea_level;
		const int w = int(width);
		const int x = ((int(p.x + .5f) % w) + w) % w;
		const int y = std::clamp(int(p.y + .5f), 0, int(height) - 1);
		return std::max(float(heights[size_t(y) * width + x]) * height_scale, sea_level);
	}
	// A route's point list (FUN_1413f6220): points are (x, EU4 height, map y from the top); empty when unusable.
	static std::vector<glm::vec3> route_points(preview_catalog::trade_route_curve const& route, std::span<const glm::vec2> node_positions,
			std::span<const uint8_t> heights, unsigned width, unsigned height) {
		std::vector<glm::vec3> points;
		if(!width || !height || route.from >= node_positions.size() || route.to >= node_positions.size() || route.control.empty())
			return points;
		const auto start = node_positions[route.from], end = node_positions[route.to];
		if(start.x < 0.f || end.x < 0.f) return points;
		const auto lift = [&](glm::vec2 p) {
			const int x = std::clamp(int(p.x + .5f), 0, int(width) - 1);
			return glm::vec3(p.x, lift_height({float(x), p.y}, heights, width, height), p.y);
		};
		const auto push = [&](glm::vec3 p) {
			if(!points.empty()) {
				const float half = float(width / 2);
				while(std::abs(points.back().x - p.x) > half) p.x += points.back().x - p.x >= 0.f ? float(width) : -float(width);
			}
			points.push_back(p);
		};
		// The guard points extend each end along its first control point; across the map's seam that point is a world-width
		// away, so it is taken on the node's side first (otherwise the guard flings the curve across the whole map).
		const auto beside = [&](glm::vec3 p, glm::vec3 anchor) {
			const float half = float(width / 2);
			while(std::abs(p.x - anchor.x) > half) p.x += anchor.x > p.x ? float(width) : -float(width);
			return p;
		};
		const auto from = lift(start), to = lift(end);
		const auto first = beside(lift(route.control.front()), from), last = beside(lift(route.control.back()), to);
		push(from + guard_scale * (from - first));
		push(from);
		for(auto const& c : route.control) push(lift(c));
		push(to);
		push(to + guard_scale * (to - last));
		return points;
	}

	static std::vector<vertex> build(std::span<const preview_catalog::trade_route_curve> routes, std::span<const glm::vec2> node_positions,
			std::span<const uint8_t> heights, unsigned width, unsigned height) {
		std::vector<vertex> mesh;
		if(!width || !height) return mesh;
		for(auto const& route : routes) {
			const auto points = route_points(route, node_positions, heights, width, height);
			if(points.empty()) continue;
			const size_t first_vertex = mesh.size();
			float travelled = 0.f;
			glm::vec3 previous_side{};
			std::vector<vertex> strip;
			const int count = int(points.size());
			for(int i = 1; i + 2 < count; ++i) {
				const int steps = samples_per_segment + (i + 3 == count ? 1 : 0);
				for(int k = 0; k < steps; ++k) {
					const float t = float(k) / float(samples_per_segment);
					const auto p = catmull_rom(points[i - 1], points[i], points[i + 1], points[i + 2], t);
					const auto q = catmull_rom(points[i - 1], points[i], points[i + 1], points[i + 2], t + direction_step);
					// EU4's z runs north, Mercator's map y south: the direction's z is -dy.
					const glm::vec3 direction{q.x - p.x, q.y - p.y, -(q.z - p.z)};
					const float step = glm::length(direction);
					glm::vec3 raw = glm::cross(direction, glm::vec3(0.f, 1.f, 0.f));
					raw = glm::dot(raw, raw) > 1e-12f ? glm::normalize(raw) : previous_side;
					glm::vec3 side = raw;
					if(i != 1) {
						side = .5f * (raw + previous_side);
						side = glm::dot(side, side) > 1e-12f ? glm::normalize(side) : raw;
					}
					previous_side = raw;
					const glm::vec2 map_side{side.x, -side.z};
					strip.push_back({p.x, p.z, travelled, 0.f, map_side.x, map_side.y, 0.f});
					strip.push_back({p.x, p.z, travelled, 1.f, -map_side.x, -map_side.y, 0.f});
					travelled += step;
				}
			}
			for(size_t s = 0; s + 3 < strip.size(); s += 2) {
				for(auto index : {0, 1, 2, 2, 1, 3}) mesh.push_back(strip[s + index]);
			}
			for(size_t v = first_vertex; v < mesh.size(); ++v) mesh[v].length = travelled;
		}
		return mesh;
	}

	// FUN_1413f9520 binds the type's first and third textures (+0x90, +0xd0: textureFile, textureFile2) with the TradeRouteTrade
	// effect in trade mode (route +0x58 clear), and its second (+0xb0: textureFile3, the dashed line) with TradeRoute otherwise.
	void initialize(std::vector<vertex> const& mesh, GLuint diffuse_texture, GLuint normal_texture, GLuint dash_texture) {
		diffuse = diffuse_texture;
		normal = normal_texture;
		dashes = dash_texture;
		if(mesh.empty() || (!diffuse && !dashes)) return;
		constexpr char vertex_glsl[] = R"GLSL(
layout(location=0) in vec4 point_uv;
layout(location=1) in vec3 side_length;
uniform vec2 map_center;
uniform vec2 map_size;
uniform float route_scale;
out vec2 route_uv;
out float route_length;
void main() {
	// traderoute.shader VertexShader: vScale = vInfo.y x 2.5; xz += tangent.xz x vScale. Both vertices of a pair sit on
	// the curve point and take its height (FUN_1413f9ce0).
	vec2 at = point_uv.xy + side_length.xy * route_scale;
	vec4 clip = project_map_point(at - map_center, relief_at(point_uv.xy / map_size));
	clip.z -= .0006 * clip.w;
	gl_Position = clip;
	route_uv = point_uv.zw;
	route_length = side_length.z;
}
)GLSL";
		constexpr char fragment_glsl[] = R"GLSL(
in vec2 route_uv;
in float route_length;
uniform sampler2D route_diffuse;
uniform sampler2D route_normal;
uniform float route_scale;
uniform float route_time;
uniform float route_opacity;
uniform float route_width;
uniform bool route_trade;
uniform vec2 map_vertical_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	// traderoute.shader PixelShaderTrade, TRADEROUTE_FADE_START = TRADEROUTE_FADE_END = 2.
	float fade_end = route_length - (route_uv.x + 2.0);
	fade_end = fade_end * clamp(1.0 - fade_end / -2.0, 0.0, 1.0);
	float fade_start = route_uv.x - 2.0;
	fade_start = fade_start * clamp(1.0 - fade_start / -2.0, 0.0, 1.0);
	float alpha = clamp(fade_start, 0.0, 1.0) * clamp(fade_end, 0.0, 1.0);
	vec4 color;
	if(route_trade) {
		vec2 uv = vec2((route_uv.x - route_time * 4.0) * (0.16 / route_scale), route_uv.y);
		color = texture(route_diffuse, uv);
		color.rgb = clamp(color.rgb * scene_diffuse(geographic_normal(texture(route_normal, uv).rgb), object_light), 0.0, 1.0);
	} else {
		// PixelShader: no scroll or lighting, and the repeat uses vInfo.y itself, not vScale.
		color = texture(route_diffuse, vec2(route_uv.x * (0.16 / route_width), route_uv.y));
	}
	frag_color = vec4(color.rgb, color.a * alpha * route_opacity);
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + vertex_glsl,
			std::string(preview_lighting_glsl) + fragment_glsl);
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "route_diffuse"), 16);
		glUniform1i(glGetUniformLocation(program, "route_normal"), 17);
		glGenVertexArrays(1, &vao);
		glGenBuffers(1, &vbo);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(vertex), mesh.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(vertex), nullptr);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(vertex), reinterpret_cast<void const*>(offsetof(vertex, side_x)));
		glEnableVertexAttribArray(1);
		glBindVertexArray(0);
		vertices = GLsizei(mesh.size());
	}

	unsigned draw(preview_camera const& pose, glm::vec2 pos, float displacement, unsigned sections, glm::vec2 map_vertical_clip,
			float time, bool trade) const {
		const GLuint first = trade ? diffuse : dashes;
		if(!program || !vertices || !first) return 0;
		glUseProgram(program);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		if(pose.perspective) glDepthMask(GL_FALSE);
		glUniform2fv(glGetUniformLocation(program, "viewport"), 1, &pose.viewport.x);
		glUniform2fv(glGetUniformLocation(program, "map_vertical_clip"), 1, &map_vertical_clip.x);
		glUniform2fv(glGetUniformLocation(program, "map_size"), 1, &pose.size.x);
		glUniformMatrix4fv(glGetUniformLocation(program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
		glUniform1i(glGetUniformLocation(program, "height_grid"), 5);
		glUniform1i(glGetUniformLocation(program, "height_sections"), GLint(sections));
		glUniform1f(glGetUniformLocation(program, "relief_amount"), displacement);
		glUniform1f(glGetUniformLocation(program, "route_scale"), route_width * 2.5f);
		glUniform1f(glGetUniformLocation(program, "route_time"), time);
		glUniform1f(glGetUniformLocation(program, "route_opacity"), 1.f);
		glUniform1f(glGetUniformLocation(program, "route_width"), route_width);
		glUniform1i(glGetUniformLocation(program, "route_trade"), trade);
		GLint active_unit = 0, bound[2]{};
		glGetIntegerv(GL_ACTIVE_TEXTURE, &active_unit);
		glActiveTexture(GL_TEXTURE16);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[0]);
		glBindTexture(GL_TEXTURE_2D, first);
		glActiveTexture(GL_TEXTURE17);
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[1]);
		glBindTexture(GL_TEXTURE_2D, normal);
		glBindVertexArray(vao);
		unsigned submissions = 0;
		for(int copy = -1; copy <= 1; ++copy) {
			const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
			glUniform2fv(glGetUniformLocation(program, "map_center"), 1, &center.x);
			glDrawArrays(GL_TRIANGLES, 0, vertices);
			++submissions;
		}
		glBindVertexArray(0);
		glBindTexture(GL_TEXTURE_2D, GLuint(bound[1]));
		glActiveTexture(GL_TEXTURE16);
		glBindTexture(GL_TEXTURE_2D, GLuint(bound[0]));
		glActiveTexture(GLenum(active_unit));
		if(pose.perspective) glDepthMask(GL_TRUE);
		return submissions;
	}
};
}
}
