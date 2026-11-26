#pragma once

namespace extension {
namespace {
constexpr char preview_contours_glsl[] = R"GLSL(
const vec2 edge_mid[4] = vec2[4](vec2(.5, 0.0), vec2(1.0, .5), vec2(.5, 1.0), vec2(0.0, .5));
const ivec2 cell_corner[4] = ivec2[4](ivec2(0), ivec2(1, 0), ivec2(1), ivec2(0, 1));
const ivec2 across_edge[4] = ivec2[4](ivec2(0, -1), ivec2(1, 0), ivec2(0, 1), ivec2(-1, 0));

uniform bool refine_border_junctions;

int read_id(ivec2 p, ivec2 size);

float combined_shore_opacity(float alpha, float fragment_fraction) {
	// The single stroke matches source-over blending when both original strokes coincide.
	return alpha * (1.0 - alpha * fragment_fraction * (1.0 - fragment_fraction));
}

vec4 junction_coverage(vec2 f, float width) {
	vec2 side = smoothstep(vec2(-width), vec2(width), f - vec2(.5));
	return vec4((1.0 - side.x) * (1.0 - side.y), side.x * (1.0 - side.y), side.x * side.y, (1.0 - side.x) * side.y);
}

vec2 contour_crossing_point(ivec2 p, ivec2 size, int edge) {
	bool horizontal = (edge & 1) == 0;
	ivec2 start = p + ivec2(edge == 1 ? 1 : 0, edge == 2 ? 1 : 0);
	float offset = contour_crossing_offset(start, size, horizontal);
	return edge_mid[edge] + (horizontal ? vec2(offset, 0.0) : vec2(0.0, offset));
}

vec2 preceding_midpoint(ivec2 p, ivec2 size, int edge, int before, int after, vec2 other) {
	ivec2 offset = across_edge[edge];
	ivec2 neighbor = p + offset;
	// Reflect the local direction when the neighboring edge terminates at a junction.
	vec2 fallback = 2.0 * contour_crossing_point(p, size, edge) - other;
	if(neighbor.y < 0 || neighbor.y >= size.y - 1) return fallback;
	int opposite_face = (edge + 2) & 3;
	int ids[4];
	ids[opposite_face] = after;
	ids[(opposite_face + 1) & 3] = before;
	for(int j = 2; j < 4; ++j) {
		int corner = (opposite_face + j) & 3;
		ids[corner] = read_id(neighbor + cell_corner[corner], size);
		if(ids[corner] != before && ids[corner] != after) {
			// The other cell has a radial junction arm. Match its tangent on the shared face.
			return refine_border_junctions ? other + vec2(offset) : fallback;
		}
	}
	int next = -1;
	for(int j = 1; j < 4; ++j) {
		int candidate = (opposite_face + j) & 3;
		if(ids[candidate] == ids[(candidate + 1) & 3]) continue;
		if(next >= 0) return fallback;
		next = candidate;
	}
	return next >= 0 ? vec2(offset) + contour_crossing_point(neighbor, size, next) : fallback;
}

float contour_distance(ivec2 p, ivec2 size, vec2 f, int first, int second, int ids[4], float amount, out vec2 normal) {
	vec2 a = contour_crossing_point(p, size, first), b = contour_crossing_point(p, size, second);
	vec2 chord = b - a;
	vec2 direction = normalize(chord);
	normal = vec2(-direction.y, direction.x);
	if(amount <= 0.0) return dot(f - a, normal);
	vec2 before = preceding_midpoint(p, size, first, ids[first], ids[(first + 1) & 3], b);
	vec2 after = preceding_midpoint(p, size, second, ids[second], ids[(second + 1) & 3], a);
	vec2 c = a + mix(direction, normalize(b - before), amount) * (length(chord) / 3.0);
	vec2 d = b + mix(-direction, normalize(a - after), amount) * (length(chord) / 3.0);
	// Invert the monotonically increasing projection onto the original chord.
	float t = clamp(dot(f - a, chord) / dot(chord, chord), 0.0, 1.0);
	vec2 point, tangent;
	for(int step = 0; step < 3; ++step) {
		vec2 p0 = mix(mix(a, c, t), mix(c, d, t), t);
		vec2 p1 = mix(mix(c, d, t), mix(d, b, t), t);
		point = mix(p0, p1, t);
		tangent = p1 - p0;
		if(step < 2) t = clamp(t + dot(f - point, direction) / max(.00001, 3.0 * dot(tangent, direction)), 0.0, 1.0);
	}
	normal = normalize(vec2(-tangent.y, tangent.x));
	return dot(f - point, normal);
}
)GLSL";
}
}
