#pragma once
#include <unordered_set>
#include <algorithm>
#include <array>
#include <chrono>
#include <execution>
#include <future>
#include <memory>

#include <queue>
#include <unordered_map>
#include "world_preview_rivers.hpp"
#include "world_preview_map_glsl.hpp"

namespace extension {
namespace {
class preview_boundaries {
	enum : unsigned { river_small, river_large, sea, province_line, nation_line, coast, lake, kinds };
	static constexpr unsigned tile_size = 128;
	struct point { uint16_t x, y; };
	struct segment { point a, b; std::array<uint16_t, 2> attributes{}; };
	struct range { GLuint first, count; };
	struct tile {
		unsigned x, y;
		std::array<range, kinds> lines{};
		range land{};
	};
	struct draw_call { GLuint count, instances, first, base; };
	std::vector<tile> tiles;
	std::vector<draw_call> draw_calls;
	std::vector<segment> land_segments, tile_upload;
	std::vector<unsigned> province_tile_offsets, province_tiles;
	std::array<GLuint, kinds> vaos{}, vbos{};
	// Per river segment, the smoothed flow direction at each end (signed bytes: a.x, a.y, b.x, b.y).
	using river_tangent = std::array<int8_t, 4>;
	std::array<GLuint, 2> river_tangent_vbos{}, river_taper_vbos{};
	GLuint program = 0, indirect = 0;
	GLint transform_loc = -1, viewport_loc = -1, color_loc = -1, width_loc = -1;
	// EU4's strait crossings (map/adjacencies.csv, type sea): dashed strips, drawn with the line program.
	GLuint strait_vao = 0, strait_vbo = 0;
	GLsizei strait_count = 0;
	GLint strait_loc = -1, strait_dash_loc = -1;
	// EU4's country border ribbon (border.shader with border7 / border7data): a mesh along each country border.
	GLuint ribbon_program = 0, ribbon_vao = 0, ribbon_vbo = 0;
	GLsizei ribbon_vertices = 0;
	// EU4's state borders (draw_state_borders): a soft dark band where one owner's provinces in different areas meet.
	GLuint state_program = 0, state_vao = 0, state_vbo = 0;
	GLsizei state_vertices = 0;
	// EU4's selected-province glow (border.shader's GLOW_COLOR and GLOW_AMOUNT): a strip along the selected province's
	// borders, rebuilt when the selection changes. Shore segments are kept for coastal provinces.
	GLuint selection_program = 0, selection_vao = 0, selection_vbo = 0;
	GLsizei selection_vertices = 0;
	uint16_t selection_built = 0;
	std::vector<segment> shore_segments, sea_segments;
	std::vector<unsigned> selection_owners;
	bool river_tapers_built = false; // river segments carry their distance from an upstream end (for the taper)
	GLint active_loc = -1, highlight_loc = -1, highlight_radius_loc = -1, map_vertical_clip_loc = -1;
	GLint contour_offset_loc = -1;
	GLint height_grid_loc = -1, height_sections_loc = -1, relief_amount_loc = -1, map_size_loc = -1;
	GLint shade_river_loc = -1, river_segment_loc = -1, use_river_material_loc = -1, river_pass_loc = -1;

	static bool international(unsigned a, unsigned b) { return a && b && a != b; }

public:
	// Border vectorization: the marching cells join cell-edge midpoints, which follow the raster staircase.
	// Chained through their shared points, each boundary is smoothed with a few shrink-free (Taubin) passes;
	// junctions and chain ends stay fixed and every point stays within `max_shift` texels of its raster
	// position. Input points are in half-texel units; output points are in eighth-texel units.
	static constexpr float vector_units = 8.f;
	static void vectorize(std::span<segment* const> segments, float max_shift = .75f, int rounds = 8) {
		const auto key = [](point p) { return (uint32_t(p.x) << 16) | p.y; };
		std::vector<std::pair<uint32_t, uint32_t>> links;
		links.reserve(segments.size() * 2);
		for(auto* edge : segments) {
			links.emplace_back(key(edge->a), key(edge->b));
			links.emplace_back(key(edge->b), key(edge->a));
		}
		std::sort(links.begin(), links.end());
		std::vector<uint32_t> points;
		std::vector<uint32_t> first;
		for(size_t i = 0; i < links.size(); ++i)
			if(i == 0 || links[i].first != links[i - 1].first) { points.push_back(links[i].first); first.push_back(uint32_t(i)); }
		first.push_back(uint32_t(links.size()));
		const auto index_of = [&](uint32_t k) { return uint32_t(std::lower_bound(points.begin(), points.end(), k) - points.begin()); };
		const size_t count = points.size();
		std::vector<glm::vec2> origin(count), position(count), next(count);
		std::vector<std::array<uint32_t, 2>> neighbor(count);
		std::vector<uint8_t> movable(count);
		for(size_t i = 0; i < count; ++i) {
			origin[i] = position[i] = glm::vec2(float(points[i] >> 16), float(points[i] & 0xffffu)) * .5f;
			const auto degree = first[i + 1] - first[i];
			// Distinct neighbours only: a point linked twice to the same neighbour is a spur end.
			if(degree == 2 && links[first[i]].second != links[first[i] + 1].second) {
				movable[i] = 1;
				neighbor[i] = {index_of(links[first[i]].second), index_of(links[first[i] + 1].second)};
			}
		}
		const auto pass = [&](float factor) {
			for(size_t i = 0; i < count; ++i) {
				next[i] = position[i];
				if(!movable[i]) continue;
				const auto average = (position[neighbor[i][0]] + position[neighbor[i][1]]) * .5f;
				auto moved = position[i] + factor * (average - position[i]);
				const auto shift = moved - origin[i];
				const float length = glm::length(shift);
				if(length > max_shift) moved = origin[i] + shift * (max_shift / length);
				next[i] = moved;
			}
			position.swap(next);
		};
		for(int round = 0; round < rounds; ++round) { pass(.5f); pass(-.53f); }
		const auto encode = [&](point p) {
			const auto at = position[index_of(key(p))] * vector_units;
			return point{uint16_t(std::clamp(std::lround(at.x), 0L, 65535L)), uint16_t(std::clamp(std::lround(at.y), 0L, 65535L))};
		};
		std::vector<std::pair<point, point>> encoded(segments.size());
		for(size_t i = 0; i < segments.size(); ++i) encoded[i] = {encode(segments[i]->a), encode(segments[i]->b)};
		for(size_t i = 0; i < segments.size(); ++i) { segments[i]->a = encoded[i].first; segments[i]->b = encoded[i].second; }
	}

private:
	static bool international(segment const& edge, std::span<const unsigned> owners) {
		return international(owners[edge.attributes[0]], owners[edge.attributes[1]]);
	}

	void partition_land(tile& batch, std::span<const unsigned> owners, std::span<segment> dest) const {
		const auto segments = std::span(land_segments).subspan(batch.land.first, batch.land.count);
		const auto is_country = [&](segment const& edge) { return international(edge, owners); };
		const auto internal = GLuint(std::count_if(segments.begin(), segments.end(),
			[&](auto const& edge) { return !is_country(edge); }));
		std::partition_copy(segments.begin(), segments.end(), dest.begin() + internal, dest.begin(), is_country);
		batch.lines[province_line] = {batch.land.first, internal};
		batch.lines[nation_line] = {batch.land.first + internal, batch.land.count - internal};
	}

public:
	struct update_result { unsigned tiles = 0, segments = 0; };

	// defer_strips: leave the whole-map ribbon and state strips to the next draw (flush_strips), so the owner changes of
	// many days between two frames (peace treaties) rebuild them once instead of once a province.
	update_result update_province_owner(uint16_t id, unsigned old_owner, std::span<const unsigned> owners, bool defer_strips = false) {
		selection_owners.assign(owners.begin(), owners.end());
		selection_built = 0;
		const auto refs = std::span(province_tiles).subspan(province_tile_offsets[id],
			province_tile_offsets[id + 1] - province_tile_offsets[id]);
		update_result result;
		for(const auto index : refs) {
			auto& batch = tiles[index];
			const auto segments = std::span(land_segments).subspan(batch.land.first, batch.land.count);
			const auto changed = [&](segment const& edge) {
				const auto [a, b] = edge.attributes;
				if(a != id && b != id) return false;
				const auto neighbor = owners[a == id ? b : a];
				return international(old_owner, neighbor) != international(owners[id], neighbor);
			};
			if(!std::any_of(segments.begin(), segments.end(), changed)) continue;
			tile_upload.resize(batch.land.count);
			partition_land(batch, owners, tile_upload);
			glBindBuffer(GL_ARRAY_BUFFER, vbos[province_line]);
			glBufferSubData(GL_ARRAY_BUFFER, size_t(batch.land.first) * sizeof(segment),
				tile_upload.size() * sizeof(segment), tile_upload.data());
			++result.tiles;
			result.segments += batch.land.count;
		}
		// The ribbon follows the new international edges. It is rebuilt whole: its chains run across tiles.
		if(result.tiles && ribbon_vao) ribbon_dirty = true;
		// State borders change with the same edges, and also where a province gains or loses its only owner.
		if((result.tiles || !old_owner || !owners[id]) && state_vao) state_dirty = true;
		if(!defer_strips) flush_strips(owners);
		return result;
	}
	bool ribbon_dirty = false, state_dirty = false;

	size_t land_index_bytes() const {
		return (land_segments.capacity() + tile_upload.capacity()) * sizeof(segment) +
			(province_tile_offsets.capacity() + province_tiles.capacity()) * sizeof(unsigned);
	}

	preview_river_material river_material;

	void release() {
		if(strip_job.valid()) strip_job.wait();
		river_material.release();
		glDeleteProgram(program);
		glDeleteBuffers(1, &indirect);
		glDeleteBuffers(GLsizei(vbos.size()), vbos.data());
		glDeleteBuffers(GLsizei(river_tangent_vbos.size()), river_tangent_vbos.data());
		glDeleteBuffers(GLsizei(river_taper_vbos.size()), river_taper_vbos.data());
		glDeleteVertexArrays(GLsizei(vaos.size()), vaos.data());
		if(strait_vao) glDeleteVertexArrays(1, &strait_vao);
		if(ribbon_vao) glDeleteVertexArrays(1, &ribbon_vao);
		if(ribbon_vbo) glDeleteBuffers(1, &ribbon_vbo);
		for(auto& set : eu4_strips) {
			if(set.vao) glDeleteVertexArrays(1, &set.vao);
			if(set.vbo) glDeleteBuffers(1, &set.vbo);
		}
		if(ribbon_program) glDeleteProgram(ribbon_program);
		if(state_vao) glDeleteVertexArrays(1, &state_vao);
		if(state_vbo) glDeleteBuffers(1, &state_vbo);
		if(state_program) glDeleteProgram(state_program);
		if(controller_palette) glDeleteTextures(1, &controller_palette);
		if(owner_palette) glDeleteTextures(1, &owner_palette);
		if(selection_vao) glDeleteVertexArrays(1, &selection_vao);
		if(selection_vbo) glDeleteBuffers(1, &selection_vbo);
		if(selection_program) glDeleteProgram(selection_program);
		selection_built = 0;
		if(strait_vbo) glDeleteBuffers(1, &strait_vbo);
	}

	void initialize(std::vector<uint16_t> const& raster, unsigned width, unsigned height,
			std::vector<unsigned> const& owners, std::vector<uint8_t> const& lakes,
			unsigned first_water, std::vector<unsigned char> const* rivers, preview_lighting const& lighting,
			std::vector<uint8_t> const* heightmap = nullptr, float sea_level = 94.7f) {
		if(strip_job.valid()) strip_job.wait(); // a strip build reads the segments rebuilt here
		if(width >= UINT16_MAX / 2 || height >= UINT16_MAX / 2)
			throw std::runtime_error("Preview boundary coordinates exceed the supported raster size");
		using batches = std::array<std::vector<segment>, kinds>;
		batches lines;
		std::array<std::vector<river_tangent>, 2> river_tangents;
		std::array<std::vector<std::array<uint8_t, 2>>, 2> river_tapers; // texels from an upstream end x16, per segment end
		std::vector<unsigned> seen_tile(owners.size(), UINT_MAX);
		std::vector<std::pair<uint16_t, unsigned>> tile_refs;
		province_tile_offsets.resize(owners.size() + 1);
		const auto river_distances = rivers && river_material.ready() ? trace_river_distances(*rivers, width, height - 1)
			: std::vector<uint16_t>{};
		const auto water = [&](unsigned id) { return id && first_water && id >= first_water; };
		const auto kind = [&](unsigned a, unsigned b) {
			if(water(a) != water(b)) {
				const auto id = water(a) ? a : b;
				return id < lakes.size() && lakes[id] ? lake : coast;
			}
			if(water(a)) return sea;
			return province_line;
		};
		// EU4's sea coast is where its terrain meets the water plane, not the province map's edge. With a heightmap,
		// the coast line is traced on the same smoothed height field the map shader clips land with (1-2-1 weights
		// over 3x3 texels, then bilinear): marching squares at the sea level, in cells within two texels of the sea.
		const bool traced_coast = heightmap && heightmap->size() == size_t(width) * height;
		const auto smoothed = [&](int x, int y) {
			float sum = 0.f;
			for(int dy = -1; dy <= 1; ++dy)
				for(int dx = -1; dx <= 1; ++dx) {
					const int sx = (x + dx + int(width)) % int(width), sy = std::clamp(y + dy, 0, int(height) - 1);
					sum += float((*heightmap)[size_t(sy) * width + size_t(sx)]) * float((2 - std::abs(dx)) * (2 - std::abs(dy)));
				}
			return sum / 16.f;
		};
		const auto sea_province = [&](unsigned id) { return water(id) && !(id < lakes.size() && lakes[id]); };
		const auto near_sea = [&](int x, int y, unsigned& sea_id, unsigned& land_id) {
			sea_id = land_id = 0;
			for(int dy = -1; dy <= 2; ++dy)
				for(int dx = -1; dx <= 2; ++dx) {
					const int sx = (x + dx + int(width)) % int(width), sy = std::clamp(y + dy, 0, int(height) - 1);
					const unsigned id = raster[size_t(sy) * width + size_t(sx)];
					if(sea_province(id)) { if(!sea_id) sea_id = id; }
					else if(id && !water(id) && !land_id) land_id = id;
				}
			return sea_id != 0;
		};
		for(unsigned ty = 0; ty + 1 < height; ty += tile_size) {
			for(unsigned tx = 0; tx < width; tx += tile_size) {
				tile batch{tx, ty};
				batch.land.first = GLuint(land_segments.size());
				const auto tile_number = unsigned(tiles.size());
				for(unsigned i = 0; i < kinds; ++i) batch.lines[i].first = GLuint(lines[i].size());
				const unsigned end_x = std::min(tx + tile_size, width), end_y = std::min(ty + tile_size, height - 1);
				for(unsigned y = ty; y < end_y; ++y) {
					const auto* top = raster.data() + size_t(y) * width;
					const auto* bottom = top + width;
					for(unsigned x = tx; x < end_x; ++x) {
						const unsigned next = x + 1 == width ? 0 : x + 1;
						if(rivers && (*rivers)[size_t(y) * width + x] <= 11) {
							const auto code = (*rivers)[size_t(y) * width + x];
							const int rx = 2 * int(x) + 1, ry = 2 * int(y) + 1;
							const point center{uint16_t(rx), uint16_t(ry)};
							struct link { point at; unsigned type; uint16_t distance; };
							std::array<link, 8> links{};
							unsigned neighbors = 0;
							const uint16_t distance = river_distances.empty() ? 0 : river_distances[size_t(y) * width + x];
							visit_river_neighbors(*rivers, width, height - 1, x, y, [&](int dx, int dy, unsigned next_cell) {
								const auto other = (*rivers)[next_cell];
								const uint16_t midpoint = river_distances.empty() ? 0 : uint16_t((unsigned(distance) + river_distances[next_cell]) / 2);
								links[neighbors++] = {{uint16_t(rx + dx), uint16_t(ry + dy)},
									std::max(code, other) >= 6 ? river_large : river_small, midpoint};
							});
							// Join edge midpoints through ordinary channels. Sources and confluences meet at the cell center.
							if(neighbors == 2 && code > 2 && links[0].type == links[1].type) {
								lines[links[0].type].push_back({links[0].at, links[1].at, {links[0].distance, links[1].distance}});
							} else {
								for(unsigned n = 0; n < neighbors; ++n)
									lines[links[n].type].push_back({center, links[n].at, {distance, links[n].distance}});
							}
						}
						if(traced_coast) {
							// Raw heights first: most cells are nowhere near the water plane.
							const auto raw = [&](unsigned cx, unsigned cy) { return float((*heightmap)[size_t(cy) * width + cx]); };
							const float lo = std::min({raw(x, y), raw(next, y), raw(next, y + 1), raw(x, y + 1)});
							const float hi = std::max({raw(x, y), raw(next, y), raw(next, y + 1), raw(x, y + 1)});
							unsigned sea_id = 0, land_id = 0;
							if(lo <= sea_level + 2.f && hi >= sea_level - 2.f && near_sea(int(x), int(y), sea_id, land_id) && land_id) {
								// Corners: texel centres (x+.5, y+.5) ... in texel units; edges 0 top, 1 right, 2 bottom, 3 left.
								const std::array<float, 4> h{smoothed(int(x), int(y)), smoothed(int(next), int(y)),
									smoothed(int(next), int(y) + 1), smoothed(int(x), int(y) + 1)};
								const std::array<glm::vec2, 4> corner{glm::vec2(x + .5f, y + .5f), glm::vec2(x + 1.5f, y + .5f),
									glm::vec2(x + 1.5f, y + 1.5f), glm::vec2(x + .5f, y + 1.5f)};
								std::array<glm::vec2, 4> crossing{};
								std::array<bool, 4> crosses{};
								for(unsigned e = 0; e < 4; ++e) {
									const unsigned f = (e + 1) % 4;
									const bool above_e = h[e] >= sea_level, above_f = h[f] >= sea_level;
									if(above_e == above_f) continue;
									crosses[e] = true;
									const float t = (sea_level - h[e]) / (h[f] - h[e]);
									crossing[e] = glm::mix(corner[e], corner[f], t);
								}
								const auto encode = [](glm::vec2 p) {
									return point{uint16_t(std::clamp(std::lround(p.x * vector_units), 0L, 65535L)),
										uint16_t(std::clamp(std::lround(p.y * vector_units), 0L, 65535L))};
								};
								const auto add = [&](unsigned a, unsigned b) {
									lines[coast].push_back({encode(crossing[a]), encode(crossing[b]), {uint16_t(land_id), uint16_t(sea_id)}});
								};
								std::array<unsigned, 4> at{};
								unsigned n = 0;
								for(unsigned e = 0; e < 4; ++e) if(crosses[e]) at[n++] = e;
								if(n == 2) add(at[0], at[1]);
								else if(n == 4) {
									// Saddle: the cell centre decides which corners connect.
									const bool centre_above = (h[0] + h[1] + h[2] + h[3]) * .25f >= sea_level;
									if(centre_above == (h[0] >= sea_level)) { add(0, 1); add(2, 3); }
									else { add(3, 0); add(1, 2); }
								}
							}
						}
						const std::array ids{top[x], top[next], bottom[next], bottom[x]};
						if(ids[0] == ids[1] && ids[0] == ids[2] && ids[0] == ids[3]) continue;
						const auto hx = uint16_t(x * 2 + 2), hy = uint16_t(y * 2 + 2);
						const point center{hx, hy};
						const std::array<point, 4> midpoint{{
							{hx, uint16_t(hy - 1)}, {uint16_t(hx + 1), hy}, {hx, uint16_t(hy + 1)}, {uint16_t(hx - 1), hy}}};
						std::array<unsigned, 4> changed{};
						unsigned count = 0;
						for(unsigned edge = 0; edge < 4; ++edge)
							if(ids[edge] != ids[(edge + 1) % 4]) changed[count++] = edge;
						const auto emit = [&](unsigned edge, point end) {
							const auto a = ids[edge], b = ids[(edge + 1) % 4];
							const segment stroke{midpoint[edge], end, {a, b}};
							const auto type = kind(a, b);
							// The traced height coast replaces the province map's sea coast.
							if(traced_coast && type == coast) return;
							if(type != province_line) {
								lines[type].push_back(stroke);
								return;
							}
							land_segments.push_back(stroke);
							for(const auto id : {a, b}) if(seen_tile[id] != tile_number) {
								seen_tile[id] = tile_number;
								tile_refs.emplace_back(id, tile_number);
								++province_tile_offsets[id + 1];
							}
						};
						if(count == 2) {
							emit(changed[0], midpoint[changed[1]]);
						} else if(count == 4 && ids[0] == ids[2] && ids[1] == ids[3]) {
							// Keep diagonally touching land islands separate. Equal classes use the lower province ID.
							const bool cut_first = water(ids[0]) != water(ids[1]) ? !water(ids[0]) : ids[0] < ids[1];
							emit(cut_first ? 3u : 0u, midpoint[cut_first ? 0u : 1u]);
							emit(cut_first ? 1u : 2u, midpoint[cut_first ? 2u : 3u]);
						} else {
							for(unsigned i = 0; i < count; ++i) emit(changed[i], center);
						}
					}
				}
				for(unsigned i = 0; i < kinds; ++i) batch.lines[i].count = GLuint(lines[i].size()) - batch.lines[i].first;
				batch.land.count = GLuint(land_segments.size()) - batch.land.first;
				if(batch.land.count) {
					lines[province_line].resize(land_segments.size());
					partition_land(batch, owners, std::span(lines[province_line]).subspan(batch.land.first));
				}
				tiles.push_back(batch);
			}
		}
		{
			std::vector<segment*> borders;
			borders.reserve(land_segments.size() + lines[sea].size() + lines[coast].size() + lines[lake].size());
			for(auto& edge : land_segments) borders.push_back(&edge);
			for(const auto kind_index : {unsigned(sea), unsigned(coast), unsigned(lake)})
				if(!(traced_coast && kind_index == coast))
					for(auto& edge : lines[kind_index]) borders.push_back(&edge);
			vectorize(borders);
			// EU4 draws the shore line out on the water, with open water between it and the land colour: in a live view
			// of Denmark (about 21 px per map texel) the line's centre lay 0.38 to 0.48 texels off the land edge, and the
			// line runs as a smooth curve. Each shore chain is first smoothed (Taubin), so its normals no longer follow
			// the raster's half-texel steps; every point then moves 0.4 texels along its smoothed normal, toward the
			// water side read from the province raster, and a last light pass evens the result.
			{
				// Sea coasts: EU4's line lies on its heightmap coast, about 0.45 texels inside the province map's edge
				// (registered live Denmark view). Lakes keep their line 0.4 texels out on the water.
				// The province-map coast's outline sits 0.05 texels out on the water, hugging it, as EU4's does (registered live view);
				// a traced heightmap coast and lake shores sit 0.45 and 0.4 out.
				const auto offset_of = [&](unsigned shore_kind) { return shore_kind == coast ? (traced_coast ? .45f : .05f) : .4f; };
				const auto key = [](point p) { return (uint32_t(p.x) << 16) | p.y; };
				const auto province_at = [&](glm::vec2 m) {
					const int x = (int(std::floor(m.x)) % int(width) + int(width)) % int(width);
					const int y = std::clamp(int(std::floor(m.y)), 0, int(height) - 1);
					return unsigned(raster[size_t(y) * width + size_t(x)]);
				};
				const auto smooth = [](std::unordered_map<uint32_t, glm::vec2>& points,
						std::unordered_map<uint32_t, std::vector<uint32_t>> const& chain, int rounds, float max_drift) {
					const auto anchored = points;
					for(int round = 0; round < rounds; ++round)
						for(const float factor : {.6f, -.63f}) {
							auto next = points;
							for(auto& [at, p] : next) {
								const auto linked = chain.find(at);
								if(linked == chain.end() || linked->second.size() != 2) continue;
								const auto first = points.find(linked->second[0]), second = points.find(linked->second[1]);
								if(first == points.end() || second == points.end()) continue;
								p += factor * ((first->second + second->second) * .5f - points.at(at));
								const auto drift = p - anchored.at(at);
								const float length = glm::length(drift);
								if(length > max_drift) p = anchored.at(at) + drift * (max_drift / length);
							}
							points.swap(next);
						}
				};
				for(const auto shore_kind : {unsigned(coast), unsigned(lake)}) {
					auto& shore = lines[shore_kind];
					std::unordered_map<uint32_t, std::vector<uint32_t>> chain;
					std::unordered_map<uint32_t, glm::vec2> points;
					for(auto const& edge : shore) {
						chain[key(edge.a)].push_back(key(edge.b));
						chain[key(edge.b)].push_back(key(edge.a));
						points[key(edge.a)] = glm::vec2(edge.a.x, edge.a.y) / vector_units;
						points[key(edge.b)] = glm::vec2(edge.b.x, edge.b.y) / vector_units;
					}
					// 1. The coast itself, smoothed in map texels (within 0.35 texels of the traced edge).
					// Sea coasts are smoothed lightly so the line hugs bays and prongs; lakes as before.
					if(shore_kind == coast) smooth(points, chain, 10, .2f);
					else smooth(points, chain, 24, .35f);
					// 2. Each point's normal from its smoothed neighbours, turned toward the water.
					std::unordered_map<uint32_t, glm::vec2> moved_points;
					for(auto const& [at, p] : points) {
						auto const& linked = chain.at(at);
						glm::vec2 tangent{0.f};
						for(const auto other : linked) {
							const auto d = points.at(other) - p;
							const float length = glm::length(d);
							if(length > .0001f) tangent += (other == linked.front() ? -d : d) / length;
						}
						if(linked.size() == 1) tangent = points.at(linked.front()) - p;
						if(glm::length(tangent) < .0001f) continue;
						tangent = glm::normalize(tangent);
						const glm::vec2 n{-tangent.y, tangent.x};
						bool plus, minus;
						if(traced_coast && shore_kind == coast) {
							// The traced coast's water side is downhill.
							const auto height_at = [&](glm::vec2 m) { return smoothed(int(std::floor(m.x)), int(std::floor(m.y))); };
							const float ahead = height_at(p + n * .6f), behind = height_at(p - n * .6f);
							plus = ahead < behind;
							minus = !plus;
							if(std::abs(ahead - behind) < .01f) continue;
						} else {
							plus = water(province_at(p + n * .5f));
							minus = water(province_at(p - n * .5f));
						}
						if(plus == minus) continue;
						moved_points[at] = p + (plus ? n : -n) * offset_of(shore_kind);
					}
					// Points whose side was ambiguous (a strait one texel wide) follow their neighbours.
					for(auto const& [at, p] : points)
						if(!moved_points.contains(at)) {
							glm::vec2 sum{0.f};
							unsigned count = 0;
							for(const auto other : chain.at(at))
								if(const auto found = moved_points.find(other); found != moved_points.end()) {
									sum += found->second - points.at(other);
									++count;
								}
							moved_points[at] = p + (count ? sum / float(count) : glm::vec2(0.f));
						}
					// 3. A light pass evens the offset curve.
					smooth(moved_points, chain, 4, .15f);
					std::unordered_map<uint32_t, point> moved;
					for(auto const& [at, p] : moved_points)
						moved[at] = {uint16_t(std::clamp(std::lround(p.x * vector_units), 0L, 65535L)),
							uint16_t(std::clamp(std::lround(p.y * vector_units), 0L, 65535L))};
					for(auto& edge : shore) {
						edge.a = moved.at(key(edge.a));
						edge.b = moved.at(key(edge.b));
					}
				}
			}
			// EU4 builds its river meshes as smoothed curves through the raster cells. River points are kept out of
			// the border graph so a border and a river meeting at one half-texel point do not merge.
			std::vector<segment*> channels;
			channels.reserve(lines[river_small].size() + lines[river_large].size());
			for(const auto kind_index : {unsigned(river_small), unsigned(river_large)})
				for(auto& edge : lines[kind_index]) channels.push_back(&edge);
			vectorize(channels, .9f, 12);
			// Shading follows the flow direction. Each point takes the mean direction of its segments, so the
			// texture and lighting turn smoothly through joints instead of stepping at every segment.
			const auto key = [](point p) { return (uint32_t(p.x) << 16) | p.y; };
			// The texture runs along the river by arc length of the smoothed curve, as on EU4's spline meshes.
			// Raster step counts stretch it differently on each segment, which shows as blocks up close.
			{
				std::unordered_map<uint32_t, std::vector<std::pair<uint32_t, float>>> next;
				std::unordered_map<uint32_t, float> distance;
				using entry = std::pair<float, uint32_t>;
				std::priority_queue<entry, std::vector<entry>, std::greater<entry>> open;
				for(auto const* edge : channels) {
					const float length = glm::distance(glm::vec2(edge->a.x, edge->a.y), glm::vec2(edge->b.x, edge->b.y)) / vector_units;
					next[key(edge->a)].emplace_back(key(edge->b), length);
					next[key(edge->b)].emplace_back(key(edge->a), length);
					for(const auto& [end, traced] : {std::pair{edge->a, edge->attributes[0]}, std::pair{edge->b, edge->attributes[1]}})
						if(traced == 0 && !distance.contains(key(end))) {
							distance[key(end)] = 0.f;
							open.emplace(0.f, key(end));
						}
				}
				while(!open.empty()) {
					const auto [at, here] = open.top();
					open.pop();
					if(at > distance[here]) continue;
					for(const auto& [there, length] : next[here]) {
						const auto found = distance.find(there);
						if(found != distance.end() && found->second <= at + length) continue;
						distance[there] = at + length;
						open.emplace(at + length, there);
					}
				}
				const auto quarter = [&](point p) {
					const auto found = distance.find(key(p));
					return uint16_t(found == distance.end() ? 0 : std::min(std::lround(found->second * 4.f), 65534L));
				};
				if(!river_distances.empty())
					for(auto* edge : channels) edge->attributes = {quarter(edge->a), quarter(edge->b)};
			}
			std::unordered_map<uint32_t, glm::vec2> flow;
			std::unordered_map<uint32_t, unsigned> degree;
			const auto oriented = [](segment const& edge) {
				glm::vec2 d = glm::vec2(edge.b.x, edge.b.y) - glm::vec2(edge.a.x, edge.a.y);
				const float length = glm::length(d);
				if(length < .0001f) return glm::vec2(0.f);
				return (edge.attributes[1] < edge.attributes[0] ? -d : d) / length;
			};
			for(auto const* edge : channels) {
				const auto d = oriented(*edge);
				flow[key(edge->a)] += d;
				flow[key(edge->b)] += d;
				++degree[key(edge->a)];
				++degree[key(edge->b)];
			}
			const auto pack = [&](point p, glm::vec2 fallback) {
				auto d = flow[key(p)];
				d = glm::length(d) > .0001f ? glm::normalize(d) : fallback;
				// Half length marks a source, mouth or confluence, where the segment keeps a round end.
				if(degree[key(p)] != 2) d *= .5f;
				return std::pair{int8_t(std::lround(d.x * 127.f)), int8_t(std::lround(d.y * 127.f))};
			};
			for(unsigned k = 0; k < 2; ++k) {
				river_tangents[k].resize(lines[k].size());
				for(size_t n = 0; n < lines[k].size(); ++n) {
					const auto& edge = lines[k][n];
					const auto d = oriented(edge);
					const auto [ax, ay] = pack(edge.a, d);
					const auto [bx, by] = pack(edge.b, d);
					river_tangents[k][n] = {ax, ay, bx, by};
				}
			}
			// EU4 narrows a river to a thin line at its upstream ends: at source markers and also at plain free ends,
			// as on the Manzanares above Madrid, which has no source pixel. Ends at the sea or a lake are mouths and
			// keep their width. Each point records its distance along the channel from the nearest upstream end.
			{
				std::unordered_map<uint32_t, std::vector<std::pair<uint32_t, float>>> links;
				for(auto const* edge : channels) {
					const float length = glm::distance(glm::vec2(edge->a.x, edge->a.y), glm::vec2(edge->b.x, edge->b.y)) / vector_units;
					links[key(edge->a)].emplace_back(key(edge->b), length);
					links[key(edge->b)].emplace_back(key(edge->a), length);
				}
				const auto near_water = [&](uint32_t k) {
					const int cx = int(float(k >> 16) / vector_units), cy = int(float(k & 0xffffu) / vector_units);
					for(int dy = -2; dy <= 1; ++dy)
						for(int dx = -2; dx <= 1; ++dx) {
							const int sx = (cx + dx + int(width)) % int(width), sy = std::clamp(cy + dy, 0, int(height) - 1);
							if(water(raster[size_t(sy) * width + size_t(sx)])) return true;
						}
					return false;
				};
				constexpr float reach = 15.f; // texels; beyond this the taper is complete
				std::unordered_map<uint32_t, float> upstream;
				using entry = std::pair<float, uint32_t>;
				std::priority_queue<entry, std::vector<entry>, std::greater<entry>> open;
				for(auto const& [k, around] : links)
					if(around.size() == 1 && !near_water(k)) {
						upstream[k] = 0.f;
						open.emplace(0.f, k);
					}
				while(!open.empty()) {
					const auto [at, here] = open.top();
					open.pop();
					if(at > upstream[here] || at > reach) continue;
					for(const auto& [there, length] : links[here]) {
						const auto found = upstream.find(there);
						if(found != upstream.end() && found->second <= at + length) continue;
						upstream[there] = at + length;
						open.emplace(at + length, there);
					}
				}
				const auto encode = [&](point p) {
					const auto found = upstream.find(key(p));
					return uint8_t(found == upstream.end() ? 255 : std::min(std::lround(found->second * 16.f), 255L));
				};
				for(unsigned k = 0; k < 2; ++k) {
					river_tapers[k].resize(lines[k].size());
					for(size_t n = 0; n < lines[k].size(); ++n)
						river_tapers[k][n] = {encode(lines[k][n].a), encode(lines[k][n].b)};
				}
				river_tapers_built = true;
			}
			for(auto& batch : tiles)
				if(batch.land.count) partition_land(batch, owners, std::span(lines[province_line]).subspan(batch.land.first));
			ribbon_mesh = build_strips(owners, false, ribbon_half, 0, -1, province_controllers);
			state_mesh = build_strips(owners, true, state_half, 0, -1, province_controllers);
		}
		std::partial_sum(province_tile_offsets.begin(), province_tile_offsets.end(), province_tile_offsets.begin());
		auto next = province_tile_offsets;
		province_tiles.resize(tile_refs.size());
		for(const auto& [id, tile_number] : tile_refs) province_tiles[next[id]++] = tile_number;
		draw_calls.reserve(tiles.size());
		constexpr char vertex[] = R"GLSL(
layout(location=0) in uvec4 segment;
layout(location=1) in uvec2 attributes;
layout(location=2) in vec4 flow_tangents;
layout(location=3) in vec2 upstream_ends; // texels x16 from the nearest upstream end, 255 beyond
uniform bool river_segment;
uniform vec2 map_center;
uniform vec2 viewport;
uniform vec2 map_size;
uniform float half_width;
uniform vec4 stroke;
uniform ivec2 active_outline;
uniform vec4 highlight[2];
uniform vec2 highlight_radius;
uniform usampler2D border_owners;
out vec2 line_pos;
flat out float line_length;
flat out float line_width;
flat out vec4 line_ink;
flat out vec2 line_map_uv;
flat out vec4 river_endpoints;
flat out vec2 river_distance;
flat out float river_height;
flat out vec4 river_flow_tangents;
flat out vec4 line_end_tangents;
flat out vec2 line_upstream;

uint owner(uint id) {
	return texelFetch(border_owners, ivec2(id & 255u, id >> 8u), 0).r;
}

vec2 contour_segment_point(uvec2 point) {
	// Border and river segments are vectorized on the CPU in eighth-texel units.
	return vec2(point) / 8.0;
}

void main() {
	// The selected province is drawn by the glow strip (selection_program), not by recolouring its lines.
	line_width = half_width;
	line_ink = stroke;
	vec2 map_a = contour_segment_point(segment.xy);
	vec2 map_b = contour_segment_point(segment.zw);
	line_map_uv = (map_a + map_b) * .5 / map_size;
	float height_a = relief_at(map_a / map_size);
	float height_b = relief_at(map_b / map_size);
	river_endpoints = vec4(map_a, map_b);
	river_distance = vec2(attributes) * .25;
	river_height = (height_a + height_b) * .5;
	river_flow_tangents = flow_tangents;
	line_end_tangents = flow_tangents;
	line_upstream = upstream_ends / 16.0;
	vec4 clip_a = project_map_point(map_a - map_center, height_a);
	vec4 clip_b = project_map_point(map_b - map_center, height_b);
	if(clip_a.w <= .001 || clip_b.w <= .001) {
		gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
		return;
	}
	vec3 pa = clip_a.xyz / clip_a.w;
	vec3 pb = clip_b.xyz / clip_b.w;
	vec2 a = (vec2(.5) + pa.xy * vec2(.5, -.5)) * viewport;
	vec2 b = (vec2(.5) + pb.xy * vec2(.5, -.5)) * viewport;
	vec2 delta = b - a;
	float len = length(delta);
	vec2 direction = len > .00001 ? delta / len : vec2(1.0, 0.0);
	vec2 normal = vec2(-direction.y, direction.x);
	float margin = line_width + 1.0;
	float along = gl_VertexID % 2 == 0 ? -margin : len + margin;
	float across = gl_VertexID / 2 == 0 ? -margin : margin;
	vec2 p = a + along * direction + across * normal;
	float depth = mix(pa.z, pb.z, float(gl_VertexID % 2)) - .0004;
	gl_Position = vec4(2.0 * p.x / viewport.x - 1.0, 1.0 - 2.0 * p.y / viewport.y, depth, 1.0);
	line_pos = vec2(along, across);
	line_length = len;
}
)GLSL";
		constexpr char fragment[] = R"GLSL(
in vec2 line_pos;
flat in float line_length;
flat in float line_width;
flat in vec4 line_ink;
flat in vec2 line_map_uv;
flat in vec4 line_end_tangents;
flat in vec2 line_upstream;
uniform bool river_segment;
uniform bool strait_segment;
uniform vec2 strait_dash; // period and dash length, in screen pixels
uniform bool shade_river;
uniform int river_pass;
uniform bool use_river_material;
uniform vec2 map_vertical_clip;
uniform float river_taper; // texels from a source over which a river widens to full width (0: off)
uniform sampler2D river_sea_height; // the relief's sea-height codes (R8), as the map shader's water reads them
uniform bool river_sea_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	float distance_to_line = length(vec2(line_pos.x - clamp(line_pos.x, 0.0, line_length), line_pos.y));
	// EU4's rivers run as a thin line from their upstream ends, then widen to full width (see river_taper).
	float width = line_width;
	if(river_segment && river_taper > 0.0) {
		float upstream = mix(line_upstream.x, line_upstream.y, clamp(line_pos.x / max(line_length, .001), 0.0, 1.0));
		width *= mix(.15, 1.0, smoothstep(river_taper * .5, river_taper, upstream));
	}
	if(strait_segment) {
		// EU4's strait texture: square dashes along the crossing (map/terrain/strait.dds, tinted).
		if(line_pos.x < 0.0 || line_pos.x > line_length || mod(line_pos.x, strait_dash.x) > strait_dash.y) discard;
		distance_to_line = abs(line_pos.y);
	}
	if(river_pass != 0 && river_segment) {
		// River segments end nearly square, overlapping just enough to close the outside of bends. Round caps
		// would let each joint take its texture and lighting from whichever segment drew first.
		bool round_end = dot(line_end_tangents.xy, line_end_tangents.xy) < .5625 && line_pos.x < 0.0 ||
			dot(line_end_tangents.zw, line_end_tangents.zw) < .5625 && line_pos.x > line_length;
		if(!round_end) {
			if(max(-line_pos.x, line_pos.x - line_length) > .3 * width + .5) discard;
			distance_to_line = abs(line_pos.y);
		}
	}
	float coverage = 1.0 - smoothstep(max(0.0, width - 0.55), width + 0.55, distance_to_line);
	// EU4's river meshes follow the terrain below the water plane (river.shader has no fade at the mouth), and
	// rivers.bmp runs them a few texels out to sea, so the water hides their ends. Mercator strokes rivers over the
	// finished map, so it fades them by the map's own water opacity at each fragment.
	if(river_segment && river_sea_clip) {
		vec2 at = mix(river_endpoints.xy, river_endpoints.zw, clamp(line_pos.x / max(line_length, .001), 0.0, 1.0));
		coverage *= 1.0 - sea_surface_opacity(textureLod(river_sea_height, at / map_size, 0.0).r * 255.0);
		if(coverage <= .001) discard;
	}
	// River pass 1 draws only fully covered pixels and marks them in the stencil; pass 2 adds the antialiased
	// fringe outside them. Each covered pixel is blended once, so segment joints do not darken into beads.
	if(river_pass == 1 && coverage < .999) discard;
	if(river_pass == 2 && coverage >= .999) discard;
	vec3 color = line_ink.rgb;
	if(use_river_material) {
		vec4 material = shade_river_material(line_pos, line_length, width);
		frag_color = vec4(material.rgb, material.a * line_ink.a * coverage);
		return;
	}
	if(shade_river) {
		vec3 bed = geographic_normal(textureLod(river_ground_normal, line_map_uv, 0.0).rgb);
		color *= scene_diffuse(bed, object_light);
	}
	frag_color = vec4(color, line_ink.a * coverage);
}
)GLSL";
		program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + preview_contour_raster_glsl + vertex,
			std::string(preview_lighting_glsl) + preview_sea_opacity_glsl + preview_river_glsl + fragment);
		{
			constexpr char ribbon_vertex_glsl[] = R"GLSL(
layout(location=0) in vec4 point_uv;
layout(location=1) in uvec2 sides;
uniform vec2 map_center;
uniform vec2 map_size;
uniform sampler2D political_palette;
uniform sampler2D controller_palette;
uniform sampler2D owner_palette;
uniform bool owner_tint;
uniform bool controller_tint;
out vec2 ribbon_uv;
flat out vec3 plus_color;
flat out vec3 minus_color;
vec3 side_color(uint id) {
	ivec2 at = ivec2(int(id) % 256, int(id) / 256);
	// Occupied strips take the controller's colour where the province has one (FUN_1412dbfc0, kind 7).
	if(controller_tint) {
		vec4 controller = texelFetch(controller_palette, at, 0);
		if(controller.a > 0.0) return controller.rgb;
	}
	// Ribbons take the owner's country colour in every map mode (FUN_1412dbfc0 kind 5; EU4's diplomatic and other modes
	// keep foreign countries' borders in their own colours), not the map mode's province colour.
	if(owner_tint) return texelFetch(owner_palette, at, 0).rgb;
	return texelFetch(political_palette, at, 0).rgb;
}
void main() {
	vec2 map_point = point_uv.xy;
	vec4 clip = project_map_point(map_point - map_center, relief_at(map_point / map_size));
	clip.z -= .0006 * clip.w;
	gl_Position = clip;
	ribbon_uv = point_uv.zw;
	plus_color = side_color(sides.x);
	minus_color = side_color(sides.y);
}
)GLSL";
			constexpr char ribbon_fragment_glsl[] = R"GLSL(
in vec2 ribbon_uv;
flat in vec3 plus_color;
flat in vec3 minus_color;
uniform sampler2D ribbon_diffuse;
uniform sampler2D ribbon_data;
uniform float ribbon_strength;
uniform bool ribbon_untinted;
uniform vec2 map_vertical_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	if(ribbon_untinted) {
		vec4 diffuse = texture(ribbon_diffuse, ribbon_uv);
		vec4 data = texture(ribbon_data, ribbon_uv);
		frag_color = vec4(clamp(diffuse.rgb + vec3(data.r + data.g + data.b), 0.0, 1.0), diffuse.a * ribbon_strength);
		return;
	}
	// EU4 border.shader: colour = diffuse + lerp(r*T0 + g*T1 + b*T2, r*T3 + g*T4 + b*T5, data.a), alpha = diffuse.a.
	// border5data's three channels are grainy bands that take turns along the tile (blue, red, green on one side;
	// green, red, blue on the other), so together they run the whole length. EU4's plain country bands are
	// continuous, so each side's three tints are its owner colour: the band carries the channels' grain.
	vec4 diffuse = texture(ribbon_diffuse, ribbon_uv);
	vec4 data = texture(ribbon_data, ribbon_uv);
	vec3 tint = mix(minus_color, plus_color, data.a) * (data.r + data.g + data.b);
	frag_color = vec4(clamp(diffuse.rgb + tint, 0.0, 1.0), diffuse.a * ribbon_strength);
}
)GLSL";
			ribbon_program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + ribbon_vertex_glsl, ribbon_fragment_glsl);
			glUseProgram(ribbon_program);
			glUniform1i(glGetUniformLocation(ribbon_program, "political_palette"), 1);
			glUniform1i(glGetUniformLocation(ribbon_program, "ribbon_diffuse"), 16);
			glUniform1i(glGetUniformLocation(ribbon_program, "ribbon_data"), 17);
			glUniform1i(glGetUniformLocation(ribbon_program, "controller_palette"), 18);
			glUniform1i(glGetUniformLocation(ribbon_program, "owner_palette"), 19);
			// EU4's state border, measured in a live view of Aragon and Valencia at about 22 px per map texel: a dark band
			// about 13 px (0.6 texels) wide at half depth, flat for its middle 8 px, where the land falls from about 48 to
			// 14 luma (near-black at 0.7), with soft shoulders; province lines there are about 3 px wide.
			constexpr char state_fragment_glsl[] = R"GLSL(
in vec2 ribbon_uv;
uniform float state_strength;
uniform float state_half;
uniform vec2 map_vertical_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	float across = abs(ribbon_uv.y * 2.0 - 1.0) * state_half; // texels from the border
	float aa = fwidth(across);
	float depth = 1.0 - smoothstep(.17 - aa * .5, .42 + aa * .5, across);
	frag_color = vec4(.02, .02, .03, .7 * depth * state_strength);
}
)GLSL";
			state_program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + ribbon_vertex_glsl, state_fragment_glsl);
			glUseProgram(state_program);
			glUniform1i(glGetUniformLocation(state_program, "political_palette"), 1);
			// EU4 border.shader's glow on the selected province's border strip, with no border texture under it:
			//   glow = smoothstep(0, 1, GLOW_AMOUNT - |v - 0.5|) * GLOW_COLOR.a
			//   colour = GLOW_COLOR.rgb * glow, alpha = glow - 0.2
			// GLOW_COLOR is BORDER_COLOR_SELECTION (defines.lua: 1, 0.8, 0, 1). eu4.exe (FUN_1412ddf00) sets GLOW_AMOUNT
			// to 0.8 + 0.15 sin(2.5 t) for the selection, so the band swells and fades every 2.5 seconds.
			// glow_lift stands in for EU4's bloom, which washes the band's core toward pale yellow.
			//
			// Matched to live EU4 views of Paris and Troyes (about 20 px per texel), where bloom and grading spread it:
			// on internal edges a band about one texel wide, golden at its edges and pale yellow in its core, nearly
			// opaque at the peak and about half as wide at the trough; on country edges the glow lands on the
			// country ribbon (its diffuse alpha takes 0.35 off the glow), leaving a narrow pale core line over it.
			constexpr char selection_vertex_glsl[] = R"GLSL(
layout(location=0) in vec4 point_uv;
layout(location=1) in uvec2 sides;
uniform vec2 map_center;
uniform vec2 map_size;
out vec2 ribbon_uv;
flat out float country_edge;
void main() {
	vec2 map_point = point_uv.xy;
	vec4 clip = project_map_point(map_point - map_center, relief_at(map_point / map_size));
	clip.z -= .0008 * clip.w;
	gl_Position = clip;
	ribbon_uv = point_uv.zw;
	country_edge = float(sides.x);
}
)GLSL";
			constexpr char selection_fragment_glsl[] = R"GLSL(
in vec2 ribbon_uv;
flat in float country_edge;
uniform float glow_amount;
uniform vec4 glow_color;
uniform float glow_lift;
uniform vec2 map_vertical_clip;
out vec4 frag_color;
void main() {
	if(gl_FragCoord.y < map_vertical_clip.x || gl_FragCoord.y >= map_vertical_clip.y) discard;
	float across = abs(ribbon_uv.y - .5) * mix(1.0, 2.4, country_edge);
	float glow = smoothstep(0.0, 1.0, glow_amount - across) * glow_color.a;
	float coverage = clamp((glow - .2) / .65, 0.0, 1.0);
	vec3 gold = mix(glow_color.rgb, vec3(.8, .72, .9), .25) * .9;
	vec3 color = mix(gold, vec3(1.0, .93, .65), glow_lift * smoothstep(.7, 1.0, glow));
	frag_color = vec4(color, coverage * mix(1.0, .9, country_edge));
}
)GLSL";
			selection_program = ogl::create_program(std::string(preview_camera_glsl) + relief_glsl + selection_vertex_glsl, selection_fragment_glsl);
			glUseProgram(program);
		}
		lighting.bind(program);
		shade_river_loc = glGetUniformLocation(program, "shade_river");
		river_segment_loc = glGetUniformLocation(program, "river_segment");
		use_river_material_loc = glGetUniformLocation(program, "use_river_material");
		river_pass_loc = glGetUniformLocation(program, "river_pass");
		for(unsigned i = 0; i < preview_river_material::count; ++i)
			glUniform1i(glGetUniformLocation(program, preview_river_material::names[i]), preview_river_material::first_unit + GLint(i));
		glUniform1i(glGetUniformLocation(program, "river_geographic_tint"), preview_river_material::first_unit + preview_river_material::count);
		glUniform1i(glGetUniformLocation(program, "river_geographic_tint_second"), preview_river_material::first_unit + preview_river_material::count + 1);
		glUniform1i(glGetUniformLocation(program, "river_ground_normal"), preview_world_normal_unit);
		height_grid_loc = glGetUniformLocation(program, "height_grid");
		height_sections_loc = glGetUniformLocation(program, "height_sections");
		relief_amount_loc = glGetUniformLocation(program, "relief_amount");
		map_size_loc = glGetUniformLocation(program, "map_size");
		transform_loc = glGetUniformLocation(program, "map_center");
		strait_loc = glGetUniformLocation(program, "strait_segment");
		strait_dash_loc = glGetUniformLocation(program, "strait_dash");
		viewport_loc = glGetUniformLocation(program, "viewport");
		width_loc = glGetUniformLocation(program, "half_width");
		color_loc = glGetUniformLocation(program, "stroke");
		active_loc = glGetUniformLocation(program, "active_outline");
		highlight_loc = glGetUniformLocation(program, "highlight[0]");
		highlight_radius_loc = glGetUniformLocation(program, "highlight_radius");
		map_vertical_clip_loc = glGetUniformLocation(program, "map_vertical_clip");
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "border_owners"), preview_border_texture_unit);
		glUniform1i(glGetUniformLocation(program, "province_raster"), 0);
		contour_offset_loc = glGetUniformLocation(program, "contour_offset_strength");
		glGenVertexArrays(GLsizei(vaos.size()), vaos.data());
		glGenBuffers(GLsizei(vbos.size()), vbos.data());
		glGenBuffers(1, &indirect);
		for(auto [vao, vbo] : {std::pair{&ribbon_vao, &ribbon_vbo}, std::pair{&state_vao, &state_vbo}, std::pair{&selection_vao, &selection_vbo},
				std::pair{&eu4_strips[0].vao, &eu4_strips[0].vbo}, std::pair{&eu4_strips[1].vao, &eu4_strips[1].vbo},
				std::pair{&eu4_strips[2].vao, &eu4_strips[2].vbo}, std::pair{&eu4_strips[3].vao, &eu4_strips[3].vbo}}) {
			glGenVertexArrays(1, vao);
			glGenBuffers(1, vbo);
			glBindVertexArray(*vao);
			glBindBuffer(GL_ARRAY_BUFFER, *vbo);
			glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(ribbon_vertex), nullptr);
			glEnableVertexAttribArray(0);
			glVertexAttribIPointer(1, 2, GL_UNSIGNED_INT, sizeof(ribbon_vertex), reinterpret_cast<void const*>(offsetof(ribbon_vertex, plus)));
			glEnableVertexAttribArray(1);
		}
		glBindVertexArray(0);
		ribbon_vertices = upload_strips(ribbon_vbo, std::exchange(ribbon_mesh, {}));
		state_vertices = upload_strips(state_vbo, std::exchange(state_mesh, {}));
		selection_owners = owners;
		shore_segments.clear();
		for(const auto shore_kind : {unsigned(coast), unsigned(lake)})
			shore_segments.insert(shore_segments.end(), lines[shore_kind].begin(), lines[shore_kind].end());
		sea_segments = lines[sea];
		for(unsigned i = 0; i < kinds; ++i) {
			if(i == nation_line) continue;
			glBindVertexArray(vaos[i]);
			glBindBuffer(GL_ARRAY_BUFFER, vbos[i]);
			glBufferData(GL_ARRAY_BUFFER, lines[i].size() * sizeof(segment), lines[i].data(),
				i == province_line ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
			glVertexAttribIPointer(0, 4, GL_UNSIGNED_SHORT, sizeof(segment), nullptr);
			glEnableVertexAttribArray(0);
			glVertexAttribDivisor(0, 1);
			glVertexAttribIPointer(1, 2, GL_UNSIGNED_SHORT, sizeof(segment), reinterpret_cast<void const*>(offsetof(segment, attributes)));
			glEnableVertexAttribArray(1);
			glVertexAttribDivisor(1, 1);
			if(i < sea && river_tangents[i].size() == lines[i].size()) {
				if(!river_tangent_vbos[i]) glGenBuffers(1, &river_tangent_vbos[i]);
				glBindBuffer(GL_ARRAY_BUFFER, river_tangent_vbos[i]);
				glBufferData(GL_ARRAY_BUFFER, river_tangents[i].size() * sizeof(river_tangent), river_tangents[i].data(), GL_STATIC_DRAW);
				glVertexAttribPointer(2, 4, GL_BYTE, GL_TRUE, sizeof(river_tangent), nullptr);
				glEnableVertexAttribArray(2);
				glVertexAttribDivisor(2, 1);
			}
			if(i < sea && river_tapers[i].size() == lines[i].size()) {
				if(!river_taper_vbos[i]) glGenBuffers(1, &river_taper_vbos[i]);
				glBindBuffer(GL_ARRAY_BUFFER, river_taper_vbos[i]);
				glBufferData(GL_ARRAY_BUFFER, river_tapers[i].size() * 2, river_tapers[i].data(), GL_STATIC_DRAW);
				glVertexAttribPointer(3, 2, GL_UNSIGNED_BYTE, GL_FALSE, 2, nullptr);
				glEnableVertexAttribArray(3);
				glVertexAttribDivisor(3, 1);
			}
		}
	}

	struct ribbon_vertex { float x, y, u, v; uint32_t plus, minus; };
	std::vector<ribbon_vertex> ribbon_mesh, state_mesh;

	// EU4 draws country borders as meshes along each border with its border texture across them. The vectorised
	// land borders between different owners are chained into polylines; each becomes a strip ribbon_half texels to
	// either side, mitred at its joints, with the texture running along the arc length (one repeat per
	// ribbon_tile texels) and across from the strip's + side (v = 0) to its - side (v = 1). Each section records
	// the province on either side, read from the raster, for the tint.
	// State borders use the same strips, state_half texels to either side, between provinces of one owner whose EU4
	// areas differ.
	static constexpr float ribbon_tile = 2.5f, state_half = .5f;
	// Every EU4 border strip is NGraphics.BORDER_WIDTH x 0.5 to either side (FUN_1412eaf80); set before initialize.
	float ribbon_half = .75f;
	// The selection strip's half width in texels, and how far EU4's bloom lifts its core (see selection_program).
	static constexpr float selection_half = .5f;
	static inline float selection_bloom = .2f; // ribbon_tile: 1 / BORDER_TILE (0.4)
	static int ribbon_smoothing() {
		static const int rounds = [] {
			wchar_t value[8]{};
			return GetEnvironmentVariableW(L"MERCATOR_RIBBON_SMOOTH", value, 8) > 0 ? _wtoi(value) : 0;
		}();
		return rounds;
	}
	static GLsizei upload_strips(GLuint vbo, std::vector<ribbon_vertex> const& mesh) {
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, mesh.size() * sizeof(ribbon_vertex), mesh.data(), GL_STATIC_DRAW);
		return GLsizei(mesh.size());
	}
	// The province's controller (its owner where none is recorded).
	static unsigned controller(unsigned id, std::span<const unsigned> owners, std::span<const unsigned> controllers) {
		return id < controllers.size() ? controllers[id] : owners[id];
	}
	unsigned controller(unsigned id, std::span<const unsigned> owners) const { return controller(id, owners, province_controllers); }
	// FUN_1412dbfc0: an edge whose sides differ in owner or controller is kind 7 when either side's controller is set
	// (occupied), and kind 4/5 (the country ribbon) otherwise.
	static bool occupied_edge(segment const& edge, std::span<const unsigned> owners, std::span<const unsigned> controllers) {
		const auto [a, b] = edge.attributes;
		if(std::max(a, b) >= owners.size()) return false;
		if(owners[a] == owners[b] && controller(a, owners, controllers) == controller(b, owners, controllers)) return false;
		const auto occupied = [&](unsigned id) { return owners[id] && controller(id, owners, controllers) != owners[id]; };
		return occupied(a) || occupied(b);
	}
	bool occupied_edge(segment const& edge, std::span<const unsigned> owners) const { return occupied_edge(edge, owners, province_controllers); }
	// Whether occupied edges get their own kind (7, border7.dds: the toothed strip). Off: the owner reports base EU4 draws
	// no teeth on occupied provinces (2026-12-16, Girona under occupation), so they keep their plain or country edge and
	// the occupation shows by its stripes alone. Which texture eu4.exe binds for pass 7 (FUN_1412d9b70 builds the names
	// from "map/terrain/border") is not traced.
	bool toothed_occupation = false;
	bool occupied_kind(segment const& edge, std::span<const unsigned> owners, std::span<const unsigned> controllers) const {
		return toothed_occupation && occupied_edge(edge, owners, controllers);
	}
	bool state_edge(segment const& edge, std::span<const unsigned> owners, std::span<const unsigned> controllers) const {
		const auto [a, b] = edge.attributes;
		if(std::max(a, b) >= province_areas.size() || !owners[a] || owners[a] != owners[b]) return false;
		if(occupied_kind(edge, owners, controllers)) return false;
		return province_areas[a] && province_areas[b] && province_areas[a] != province_areas[b];
	}
	bool state_edge(segment const& edge, std::span<const unsigned> owners) const { return state_edge(edge, owners, province_controllers); }
	// eu4_set: the strips run along one of EU4's untinted border kinds instead (see eu4_strip_set).
	std::vector<ribbon_vertex> build_strips(std::span<const unsigned> owners, bool state, float half, uint16_t selection,
			int eu4_set, std::span<const unsigned> controllers) const {
		const bool sea_zones = eu4_set == sea_strips;
		std::vector<ribbon_vertex> mesh;
		const auto key = [](point p) { return (uint32_t(p.x) << 16) | p.y; };
		std::unordered_map<uint32_t, std::vector<uint32_t>> next;
		// The two provinces each edge divides, keyed by its direction: the marching cells emit every stroke with its
		// first province on the left of travel, the side the strip's + normal (-dy, dx) points to.
		std::unordered_map<uint64_t, std::array<uint16_t, 2>> provinces;
		const auto edge_key = [](uint32_t a, uint32_t b) { return a < b ? (uint64_t(a) << 32) | b : (uint64_t(b) << 32) | a; };
		const auto wanted = [&](segment const& edge) {
			if(selection) return edge.attributes[0] == selection || edge.attributes[1] == selection;
			return state ? state_edge(edge, owners, controllers) : international(edge, owners) && !occupied_kind(edge, owners, controllers);
		};
		for(auto const& edge : selection ? std::span(shore_segments) : std::span<const segment>()) {
			if(!wanted(edge) || key(edge.a) == key(edge.b)) continue;
			next[key(edge.a)].push_back(key(edge.b));
			next[key(edge.b)].push_back(key(edge.a));
		}
		// EU4's kind 1 runs along shores too (FUN_1412dbfc0: land beside sea with neither +0x22a flag).
		for(auto const& edge : eu4_set == plain_strips ? std::span(shore_segments) : std::span<const segment>()) {
			if(key(edge.a) == key(edge.b)) continue;
			next[key(edge.a)].push_back(key(edge.b));
			next[key(edge.b)].push_back(key(edge.a));
			provinces[(uint64_t(key(edge.a)) << 32) | key(edge.b)] = edge.attributes;
			provinces[(uint64_t(key(edge.b)) << 32) | key(edge.a)] = {edge.attributes[1], edge.attributes[0]};
		}
		for(auto const& edge : sea_zones ? std::span(sea_segments) : std::span(land_segments)) {
			if(eu4_set == plain_strips) {
				if(international(edge, owners) || state_edge(edge, owners, controllers) || occupied_kind(edge, owners, controllers)) continue;
			} else if(eu4_set == occupied_strips) {
				if(!occupied_kind(edge, owners, controllers)) continue;
			} else if(eu4_set == state_strips) {
				if(!state_edge(edge, owners, controllers)) continue;
			} else if(!sea_zones && !wanted(edge)) continue;
			if(key(edge.a) == key(edge.b)) continue;
			next[key(edge.a)].push_back(key(edge.b));
			next[key(edge.b)].push_back(key(edge.a));
			provinces[(uint64_t(key(edge.a)) << 32) | key(edge.b)] = edge.attributes;
			provinces[(uint64_t(key(edge.b)) << 32) | key(edge.a)] = {edge.attributes[1], edge.attributes[0]};
		}
		const auto at = [](uint32_t k) { return glm::vec2(float(k >> 16), float(k & 0xffffu)) / vector_units; };
		std::unordered_set<uint64_t> used;
		const auto walk = [&](uint32_t start, uint32_t first) {
			std::vector<uint32_t> chain{start, first};
			used.insert(edge_key(start, first));
			while(true) {
				const auto here = chain.back();
				auto const& links = next[here];
				if(links.size() != 2) break;
				const auto onward = links[0] == chain[chain.size() - 2] ? links[1] : links[0];
				if(used.contains(edge_key(here, onward))) break;
				used.insert(edge_key(here, onward));
				chain.push_back(onward);
			}
			// Polyline to strip. The ribbon is wider than the raster's half-texel steps, so the chain is smoothed first
			// (Taubin, ends fixed, each point within 0.45 texels of the border) and each point's normal is taken from
			// its neighbours two points away; mitring every step would zigzag the ribbon's edges.
			std::vector<glm::vec2> p;
			for(const auto k : chain) p.push_back(at(k));
			const size_t n = p.size();
			const bool closed = n > 3 && chain.front() == chain.back();
			{
				const auto origin = p;
				// EU4's state and country borders keep the province map's wiggle, so this pass is off for both (they keep the
				// border's own light smoothing from vectorize); MERCATOR_RIBBON_SMOOTH sets the ribbon's rounds for study.
				const int rounds = state || selection || eu4_set >= 0 ? 0 : ribbon_smoothing();
				for(int round = 0; round < rounds; ++round)
					for(const float factor : {.6f, -.63f}) {
						auto moved = p;
						for(size_t i = 0; i < n; ++i) {
							const bool end = i == 0 || i + 1 == n;
							if(end && !closed) continue;
							const auto& before = i == 0 ? p[n - 2] : p[i - 1];
							const auto& after = i + 1 == n ? p[1] : p[i + 1];
							moved[i] = p[i] + factor * ((before + after) * .5f - p[i]);
							const auto drift = moved[i] - origin[i];
							const float len = glm::length(drift);
							if(len > .45f) moved[i] = origin[i] + drift * (.45f / len);
						}
						if(closed) moved[n - 1] = moved[0];
						p.swap(moved);
					}
			}
			std::vector<glm::vec2> normal(n - 1), offset(n);
			for(size_t i = 0; i + 1 < n; ++i) {
				const auto d = p[i + 1] - p[i];
				const float len = glm::length(d);
				normal[i] = len > 1e-5f ? glm::vec2(-d.y, d.x) / len : glm::vec2(0.f, 1.f);
			}
			for(size_t i = 0; i < n; ++i) {
				const auto index = [&](long k) {
					if(closed) return size_t(((k % long(n - 1)) + long(n - 1)) % long(n - 1));
					return size_t(std::clamp(k, 0L, long(n) - 1));
				};
				const long reach = state || selection || eu4_set >= 0 || !ribbon_smoothing() ? 1 : 2;
				auto d = p[index(long(i) + reach)] - p[index(long(i) - reach)];
				const float len = glm::length(d);
				const glm::vec2 m = len > 1e-5f ? glm::vec2(-d.y, d.x) / len : (i + 1 < n ? normal[i] : normal[n - 2]);
				offset[i] = m * half;
			}
			// Each section is tinted by the two provinces its edge divides, taken in the direction the chain runs.
			// (Reading the raster beside the line instead swaps sides wherever the smoothed line crosses a stair.)
			float u = 0.f;
			for(size_t i = 0; i + 1 < n; ++i) {
				const float len = glm::distance(p[i], p[i + 1]);
				const auto pair = provinces[(uint64_t(chain[i]) << 32) | chain[i + 1]];
				uint32_t plus = pair[0], minus = pair[1];
				// The selection strip records instead whether the edge is a country border (EU4 glows over the ribbon there).
				if(selection) {
					const auto owner = [&](uint32_t id) { return id < owners.size() ? owners[id] : 0u; };
					plus = international(owner(plus), owner(minus)) ? 1u : 0u;
					minus = 0;
				}
				const float u0 = u / ribbon_tile, u1 = (u + len) / ribbon_tile;
				const ribbon_vertex a0{p[i].x + offset[i].x, p[i].y + offset[i].y, u0, 0.f, plus, minus};
				const ribbon_vertex b0{p[i].x - offset[i].x, p[i].y - offset[i].y, u0, 1.f, plus, minus};
				const ribbon_vertex a1{p[i + 1].x + offset[i + 1].x, p[i + 1].y + offset[i + 1].y, u1, 0.f, plus, minus};
				const ribbon_vertex b1{p[i + 1].x - offset[i + 1].x, p[i + 1].y - offset[i + 1].y, u1, 1.f, plus, minus};
				mesh.insert(mesh.end(), {a0, b0, a1, a1, b0, b1});
				u += len;
			}
		};
		// Open chains start at ends and junctions; what remains are closed loops.
		for(auto const& [k, links] : next)
			if(links.size() != 2)
				for(const auto other : links)
					if(!used.contains(edge_key(k, other))) walk(k, other);
		for(auto const& [k, links] : next)
			for(const auto other : links)
				if(!used.contains(edge_key(k, other))) walk(k, other);
		return mesh;
	}

public:
	std::vector<uint16_t> province_areas; // EU4 area per compact province (0 for none), for state borders; set before initialize
	bool ribbon_available = false; // EU4's border textures loaded (the map pass binds them)
	// EU4's main menu: province lines, shores, rivers and straits only; no country ribbon, state, occupation or sea lines.
	bool province_lines_only = false;
	static constexpr GLint sea_height_unit = 40;
	GLuint sea_height_texture = 0; // the relief's sea heights: river ends fade under the water (0: no fade)
	// EU4's untinted border kinds, each a strip set with its own texture pair. FUN_1412dd0c0 gives every border a kind
	// once (FUN_1412dbfc0) and FUN_1412ddf00 draws pass i with border{i}; passes 4, 5 and 7 are tinted, these are not:
	//   sea_strips   kind 0, border0: both sides sea;
	//   plain_strips kind 1, border1: land beside sea, or land of one owner and controller;
	//   state_strips kind 6, border6: one owner, both owned, different areas (province +0x40).
	//   occupied_strips kind 7, border7: sides differing in owner or controller, one occupied; tinted per side by the
	//                   controller's colour (country +0x2510), as the ribbon is by the owner's.
	// The country ribbon is kind 5 (border5).
	enum eu4_strip_set : int { sea_strips, plain_strips, state_strips, occupied_strips, eu4_strip_sets };
	struct eu4_strip_mesh { GLuint vao = 0, vbo = 0; GLsizei vertices = 0; std::array<GLuint, 2> material{}; };
	std::array<eu4_strip_mesh, eu4_strip_sets> eu4_strips{};
	// Every strip's half width: NGraphics.BORDER_WIDTH x 0.5 (FUN_1412eaf80).
	float eu4_half = .75f;
	void build_eu4_strips(int set, std::span<const unsigned> owners) {
		auto& strips = eu4_strips[set];
		strips.vertices = strips.material[0] && strips.material[1] && strips.vao
			? upload_strips(strips.vbo, build_strips(owners, false, eu4_half, 0, set, province_controllers)) : 0;
	}
	// Sets the texture pairs (diffuse, data) and half width after initialize, and builds the strips.
	void set_eu4_borders(std::array<std::array<GLuint, 2>, eu4_strip_sets> const& materials, float half) {
		eu4_half = half;
		for(int set = 0; set < eu4_strip_sets; ++set) {
			eu4_strips[set].material = materials[set];
			build_eu4_strips(set, selection_owners);
		}
	}
	// The ribbon, the state strips and EU4's kind 1, 6 and 7 strips (FUN_1412dd0c0 re-kinds every border) are each
	// rebuilt whole after an owner or controller change. A build reads its own copy of the owners and controllers and
	// the segments (fixed after initialize), so its five strip sets are built side by side and, with async_strips, off
	// the drawing thread: the frame keeps drawing the previous strips until the build is uploaded (collect_strips).
	struct strip_build {
		std::vector<unsigned> owners, controllers;
		std::array<bool, 5> wanted{};
		bool rebuild = false;
		std::array<std::vector<ribbon_vertex>, 5> built;
	};
	static constexpr std::array<int, 3> strip_build_eu4_sets{int(plain_strips), int(state_strips), int(occupied_strips)};
	std::future<std::unique_ptr<strip_build>> strip_job;
	bool async_strips = false; // set by the interface while the simulation runs on its own thread
	void run_strip_build(strip_build& b) const {
		std::array<size_t, 5> jobs{0, 1, 2, 3, 4};
		std::for_each(std::execution::par, jobs.begin(), jobs.end(), [&](size_t job) {
			if(!b.wanted[job]) return;
			if(job == 0) b.built[job] = build_strips(b.owners, false, ribbon_half, 0, -1, b.controllers);
			else if(job == 1) b.built[job] = build_strips(b.owners, true, state_half, 0, -1, b.controllers);
			else b.built[job] = build_strips(b.owners, false, eu4_half, 0, strip_build_eu4_sets[job - 2], b.controllers);
		});
	}
	void upload_strip_build(strip_build const& b) {
		if(b.wanted[0]) ribbon_vertices = upload_strips(ribbon_vbo, b.built[0]);
		if(b.wanted[1]) state_vertices = upload_strips(state_vbo, b.built[1]);
		if(b.rebuild)
			for(size_t i = 0; i < strip_build_eu4_sets.size(); ++i) {
				auto& strips = eu4_strips[strip_build_eu4_sets[i]];
				strips.vertices = b.wanted[2 + i] ? upload_strips(strips.vbo, b.built[2 + i]) : 0;
			}
	}
	// Uploads a finished background build; wait: also one still running.
	void collect_strips(bool wait) {
		if(!strip_job.valid()) return;
		if(!wait && strip_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
		const auto b = strip_job.get();
		upload_strip_build(*b);
	}
	void flush_strips(std::span<const unsigned> owners) {
		collect_strips(!async_strips);
		if(!ribbon_dirty && !state_dirty) return;
		// One build at a time: with one still running the flags stay set, and the next flush builds the newest owners.
		if(strip_job.valid()) return;
		auto b = std::make_unique<strip_build>();
		b->rebuild = true;
		b->wanted = {ribbon_dirty && ribbon_vao != 0, state_dirty && state_vao != 0};
		for(size_t i = 0; i < strip_build_eu4_sets.size(); ++i) {
			auto const& strips = eu4_strips[strip_build_eu4_sets[i]];
			b->wanted[2 + i] = strips.material[0] && strips.material[1] && strips.vao;
		}
		b->owners.assign(owners.begin(), owners.end());
		b->controllers = province_controllers;
		ribbon_dirty = state_dirty = false;
		if(!async_strips) {
			run_strip_build(*b);
			upload_strip_build(*b);
			return;
		}
		strip_job = std::async(std::launch::async, [this, b = std::move(b)]() mutable {
			run_strip_build(*b);
			return std::move(b);
		});
	}
	bool eu4_strips_drawn(int set) const { return eu4_strips[set].vertices != 0; }
	// Each province's controller (compact ids), and the controller colour the occupied strips are tinted with.
	std::vector<unsigned> province_controllers;
	GLuint controller_palette = 0, owner_palette = 0;
	// Each province's owner colour, as the political map paints it, for the ribbons in every map mode.
	void set_owner_colors(std::span<const uint32_t> colors) {
		const int rows = int((colors.size() + 255) / 256);
		std::vector<uint32_t> pixels(size_t(std::max(rows, 1)) * 256, 0u);
		std::copy(colors.begin(), colors.end(), pixels.begin());
		if(!owner_palette) {
			glGenTextures(1, &owner_palette);
			glBindTexture(GL_TEXTURE_2D, owner_palette);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		}
		glBindTexture(GL_TEXTURE_2D, owner_palette);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, std::max(rows, 1), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	}
	void set_controllers(std::span<const unsigned> controllers, std::span<const uint32_t> colors) {
		const bool changed = !std::equal(controllers.begin(), controllers.end(), province_controllers.begin(), province_controllers.end());
		province_controllers.assign(controllers.begin(), controllers.end());
		const int rows = int((colors.size() + 255) / 256);
		std::vector<uint32_t> pixels(size_t(rows) * 256, 0u);
		std::copy(colors.begin(), colors.end(), pixels.begin());
		if(!controller_palette) {
			glGenTextures(1, &controller_palette);
			glBindTexture(GL_TEXTURE_2D, controller_palette);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		}
		glBindTexture(GL_TEXTURE_2D, controller_palette);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, std::max(rows, 1), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		if(changed) ribbon_dirty = state_dirty = true;
	}

	// Crossing ends in map texels (top-down, like the province raster).
	void set_straits(std::vector<std::pair<glm::vec2, glm::vec2>> const& ends) {
		std::vector<segment> segments;
		const auto encode = [](glm::vec2 p) {
			return point{uint16_t(std::clamp(std::lround(p.x * vector_units), 0L, 65535L)),
				uint16_t(std::clamp(std::lround(p.y * vector_units), 0L, 65535L))};
		};
		for(auto const& [a, b] : ends) segments.push_back({encode(a), encode(b), {0, 0}});
		if(!strait_vao) glGenVertexArrays(1, &strait_vao);
		if(!strait_vbo) glGenBuffers(1, &strait_vbo);
		glBindVertexArray(strait_vao);
		glBindBuffer(GL_ARRAY_BUFFER, strait_vbo);
		glBufferData(GL_ARRAY_BUFFER, segments.size() * sizeof(segment), segments.data(), GL_STATIC_DRAW);
		glVertexAttribIPointer(0, 4, GL_UNSIGNED_SHORT, sizeof(segment), nullptr);
		glEnableVertexAttribArray(0);
		glVertexAttribDivisor(0, 1);
		glVertexAttribIPointer(1, 2, GL_UNSIGNED_SHORT, sizeof(segment), reinterpret_cast<void const*>(offsetof(segment, attributes)));
		glEnableVertexAttribArray(1);
		glVertexAttribDivisor(1, 1);
		glBindVertexArray(0);
		strait_count = GLsizei(segments.size());
	}

	unsigned draw(preview_camera const& pose, std::array<glm::vec2, 2> const& limits, glm::vec2 pos, float zoom,
			float terrain, float displacement, unsigned sections, bool borders, bool river_lines, bool river_lighting,
			GLuint river_tint, GLuint river_tint_second, float tint_mix, float visual_time,
			preview_border_style const& style,
			float vector_strength, float contour_offset, bool shore_strokes, uint16_t selected, unsigned country, glm::vec2 map_vertical_clip,
			float pulse_time = 0.f) {
		flush_strips(selection_owners); // owner changes deferred by a batch (update_province_owner's defer_strips)
		if(!program) return 0;
		unsigned submissions = 0;
		// EU4's river meshes have a world width, so the stroke scales with the map rather than the screen. In the
		// registered live Baltic view (1.55 px/texel) small rivers (raster codes 3-5) were about 2 px wide and large
		// ones about 3 px, grey and mostly opaque over the political colour, with no fade by zoom.
		const std::array river_half_texels{.62f, .95f};
		std::array<float, 2> river_radii{};
		std::array<glm::vec4, 2> river_ink{glm::vec4(.34f, .33f, .38f, .50f), glm::vec4(.28f, .34f, .385f, .80f)};
		// The installed material carries its own opacity in the riverbed alpha; only the sub-pixel fade applies to it.
		const bool textured_river = river_lines && river_lighting && river_tint && river_material.visible && river_material.ready();
		if(textured_river) river_ink[0].a = river_ink[1].a = 1.f;
		for(unsigned i = 0; i < 2; ++i) {
			const float radius = river_half_texels[i] * pose.pixels_per_texel;
			river_radii[i] = std::max(radius, .5f);
			// Below a pixel the stroke keeps its minimum width and fades instead, so its ink matches its true area.
			river_ink[i].a *= std::min(radius / .5f, 1.f);
		}
		std::array highlight{style.ink[selected_province_border], style.ink[selected_country_border]};
		for(auto& ink : highlight) ink.a *= vector_strength;
		glUseProgram(program);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glUniform1f(contour_offset_loc, contour_offset);
		glUniform2fv(viewport_loc, 1, &pose.viewport.x);
		glUniform2fv(map_vertical_clip_loc, 1, &map_vertical_clip.x);
		glUniform2fv(map_size_loc, 1, &pose.size.x);
		glUniformMatrix4fv(glGetUniformLocation(program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
		if(pose.perspective) glDepthMask(GL_FALSE);
		glUniform1i(height_grid_loc, 5);
		glUniform1i(height_sections_loc, GLint(sections));
		glUniform1f(relief_amount_loc, displacement);
		glUniform2i(active_loc, selected, GLint(country));
		glUniform4fv(highlight_loc, GLsizei(highlight.size()), &highlight.front().x);
		glUniform2f(highlight_radius_loc, style.radius[selected_province_border], style.radius[selected_country_border]);
		if(textured_river) {
			for(unsigned i = 0; i < preview_river_material::count; ++i) {
				glActiveTexture(GL_TEXTURE0 + preview_river_material::first_unit + i);
				glBindTexture(GL_TEXTURE_2D, river_material.textures[i]);
			}
			glActiveTexture(GL_TEXTURE0 + preview_river_material::first_unit + preview_river_material::count);
			glBindTexture(GL_TEXTURE_2D, river_tint);
			glActiveTexture(GL_TEXTURE0 + preview_river_material::first_unit + preview_river_material::count + 1);
			glBindTexture(GL_TEXTURE_2D, river_tint_second);
			glUniform1f(glGetUniformLocation(program, "river_tint_mix"), tint_mix);
			const auto eye = pose.eye();
			glUniform3f(glGetUniformLocation(program, "river_eye"), eye.x, eye.z, -eye.y);
			glUniform3f(glGetUniformLocation(program, "river_look"), 0.f, -pose.cosine, pose.sine);
			glUniform1i(glGetUniformLocation(program, "river_perspective"), pose.perspective);
			glUniform1f(glGetUniformLocation(program, "river_time"), visual_time);
			glUniform1f(glGetUniformLocation(program, "river_gain"), river_material.gain);
		}
		const bool clip_stencil = glIsEnabled(GL_STENCIL_TEST);
		bool river_stencil = false, rivers_marked = false, has_stencil = false;
		{
			GLint framebuffer = 0, stencil = GL_NONE;
			glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &framebuffer);
			glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, framebuffer ? GL_STENCIL_ATTACHMENT : GL_STENCIL,
				GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &stencil);
			has_stencil = stencil != GL_NONE;
		}
		if(river_lines) {
			river_stencil = has_stencil;
			if(river_stencil) glEnable(GL_STENCIL_TEST);
		}
		// Clear the river marks and hand the stencil back as the caller set it, before any border is drawn.
		const auto finish_rivers = [&] {
			if(!river_stencil) return;
			if(rivers_marked) {
				glStencilMask(2);
				glClearStencil(0);
				glClear(GL_STENCIL_BUFFER_BIT);
			}
			if(clip_stencil) {
				glStencilFunc(GL_EQUAL, 1, 1);
				glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
				glStencilMask(0);
			} else {
				glDisable(GL_STENCIL_TEST);
				glStencilMask(~0u);
			}
			river_stencil = rivers_marked = false;
		};
		glBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirect);
		// The flat map is isotropic in source texels, so the same scale applies on both axes.
		for(unsigned i = 0; i < kinds; ++i) {
			const bool river = i < sea;
			if(!river) finish_rivers();
			// The shore keeps its vector line at every zoom: it is offset onto the water, which the fragment contour
			// (bounded by the 2x2 texel cell the shore crosses) cannot follow.
			const bool shore_line = i == coast || i == lake;
			if(river ? !river_lines : !borders || (vector_strength < .01f && !shore_line)) continue;
			if(!shore_strokes && shore_line) continue;
			auto ink = river ? river_ink[i] : style.ink[i - sea];
			if(!river && !shore_line) ink.a *= vector_strength;
			// Where EU4's ribbon is drawn it is the country border at every zoom; the plain stroke would double it.
			if(i == nation_line && ribbon_vertices && ribbon_available) ink.a = 0.f;
			// EU4's border0 and border1 strips draw these lines; the fitted strokes would double them.
			if(i == sea && (eu4_strips_drawn(sea_strips) || province_lines_only)) ink.a = 0.f;
			if((i == province_line || i == coast || i == lake) && eu4_strips_drawn(plain_strips)) ink.a = 0.f;
			if(ink.a < .01f && (river || (!selected && !country))) continue;
			glUniform1i(shade_river_loc, river && river_lighting);
			glUniform1i(river_segment_loc, river);
			glUniform1i(use_river_material_loc, river && textured_river);
			glUniform1i(glGetUniformLocation(program, "river_sea_clip"), river && sea_height_texture != 0);
			if(river && sea_height_texture) {
				glActiveTexture(GL_TEXTURE0 + sea_height_unit);
				glBindTexture(GL_TEXTURE_2D, sea_height_texture);
				glUniform1i(glGetUniformLocation(program, "river_sea_height"), sea_height_unit);
			}
			// Measured on the Manzanares's upper end by Segovia (about 22 px per texel): a line about 2-3 px wide for
			// a little over a texel, widening to full width by about 3 texels.
			static const float taper_texels = [] {
				wchar_t value[16]{};
				return GetEnvironmentVariableW(L"MERCATOR_RIVER_TAPER", value, 16) > 0 ? float(_wtof(value)) : 4.f;
			}();
			glUniform1f(glGetUniformLocation(program, "river_taper"), river && river_tapers_built ? taper_texels : 0.f);
			glUniform1f(width_loc, river ? river_radii[i] : style.radius[i - sea]);
			glUniform4fv(color_loc, 1, &ink.x);
			glBindVertexArray(vaos[i == nation_line ? province_line : i]);
			const auto submit = [&] {
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				const auto lower = center + limits[0] - glm::vec2(1.f);
				const auto upper = center + limits[1] + glm::vec2(1.f);
				draw_calls.clear();
				for(auto const& batch : tiles) {
					const auto section = batch.lines[i];
					if(section.count && batch.x + tile_size + 1.f >= lower.x && batch.x <= upper.x &&
							batch.y + tile_size + 1.f >= lower.y && batch.y <= upper.y)
						draw_calls.push_back({4, section.count, 0, section.first});
				}
				if(draw_calls.empty()) continue;
				glUniform2fv(transform_loc, 1, &center.x);
				glBufferData(GL_DRAW_INDIRECT_BUFFER, draw_calls.size() * sizeof(draw_call), draw_calls.data(), GL_STREAM_DRAW);
				glMultiDrawArraysIndirect(GL_TRIANGLE_STRIP, nullptr, GLsizei(draw_calls.size()), 0);
				++submissions;
			}
			};
			// Shore lines are short overlapping segments of one translucent ink: drawn like rivers, in two stencil
			// passes, so their joints are blended once instead of darkening into beads.
			const bool shore_pass = shore_line && has_stencil;
			if(shore_pass) {
				glEnable(GL_STENCIL_TEST);
				glStencilFunc(GL_EQUAL, clip_stencil ? 1 : 0, clip_stencil ? 3u : 2u);
				glStencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
				glStencilMask(2);
				glUniform1i(river_pass_loc, 1);
				submit();
				glStencilMask(0);
				glUniform1i(river_pass_loc, 2);
				submit();
				glStencilMask(2);
				glClearStencil(0);
				glClear(GL_STENCIL_BUFFER_BIT);
				if(clip_stencil) {
					glStencilFunc(GL_EQUAL, 1, 1);
					glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
					glStencilMask(0);
				} else {
					glDisable(GL_STENCIL_TEST);
					glStencilMask(~0u);
				}
				glUniform1i(river_pass_loc, 0);
				continue;
			}
			if(!river || !river_stencil) {
				glUniform1i(river_pass_loc, 0);
				submit();
				continue;
			}
			// Stencil bit 2 marks drawn river interiors; bit 1 may hold the caller's map-edge clip.
			glStencilFunc(GL_EQUAL, clip_stencil ? 1 : 0, clip_stencil ? 3u : 2u);
			glStencilOp(GL_KEEP, GL_KEEP, GL_INVERT);
			glStencilMask(2);
			glUniform1i(river_pass_loc, 1);
			submit();
			glStencilMask(0);
			glUniform1i(river_pass_loc, 2);
			submit();
			rivers_marked = true;
		}
		finish_rivers();
		const auto draw_eu4_strips = [&](int set) {
			auto const& strips = eu4_strips[set];
			if(!strips.vertices || !borders) return;
			// COLOR_TINT stays all ones in these passes, so the colour is diffuse + r + g + b of the data texture.
			glUseProgram(ribbon_program);
			glUniform1i(glGetUniformLocation(ribbon_program, "owner_tint"), owner_palette != 0);
			GLint active_unit = 0;
			glGetIntegerv(GL_ACTIVE_TEXTURE, &active_unit);
			glActiveTexture(GL_TEXTURE19);
			glBindTexture(GL_TEXTURE_2D, owner_palette);
			glActiveTexture(GLenum(active_unit));
			glUniform2fv(glGetUniformLocation(ribbon_program, "viewport"), 1, &pose.viewport.x);
			glUniform2fv(glGetUniformLocation(ribbon_program, "map_vertical_clip"), 1, &map_vertical_clip.x);
			glUniform2fv(glGetUniformLocation(ribbon_program, "map_size"), 1, &pose.size.x);
			glUniformMatrix4fv(glGetUniformLocation(ribbon_program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
			glUniform1i(glGetUniformLocation(ribbon_program, "height_grid"), 5);
			glUniform1i(glGetUniformLocation(ribbon_program, "height_sections"), GLint(sections));
			glUniform1f(glGetUniformLocation(ribbon_program, "relief_amount"), displacement);
			glUniform1f(glGetUniformLocation(ribbon_program, "ribbon_strength"), 1.f);
			const bool tinted = set == occupied_strips;
			glUniform1i(glGetUniformLocation(ribbon_program, "ribbon_untinted"), !tinted);
			glUniform1i(glGetUniformLocation(ribbon_program, "controller_tint"), tinted && controller_palette);
			glActiveTexture(GL_TEXTURE18);
			glBindTexture(GL_TEXTURE_2D, controller_palette);
			GLint bound[2]{};
			glActiveTexture(GL_TEXTURE16);
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[0]);
			glBindTexture(GL_TEXTURE_2D, strips.material[0]);
			glActiveTexture(GL_TEXTURE17);
			glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound[1]);
			glBindTexture(GL_TEXTURE_2D, strips.material[1]);
			glBindVertexArray(strips.vao);
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				glUniform2fv(glGetUniformLocation(ribbon_program, "map_center"), 1, &center.x);
				glDrawArrays(GL_TRIANGLES, 0, strips.vertices);
				++submissions;
			}
			glUniform1i(glGetUniformLocation(ribbon_program, "ribbon_untinted"), 0);
			glUniform1i(glGetUniformLocation(ribbon_program, "controller_tint"), 0);
			glBindTexture(GL_TEXTURE_2D, GLuint(bound[1]));
			glActiveTexture(GL_TEXTURE16);
			glBindTexture(GL_TEXTURE_2D, GLuint(bound[0]));
			glUseProgram(program);
		};
		// FUN_1412ddda0 draws passes 1 up to the last, then pass 0.
		draw_eu4_strips(plain_strips);
		if(state_vertices && borders && !eu4_strips_drawn(state_strips) && !province_lines_only) {
			// State borders fade in from 1 to 2 px per texel, where the band is still about a pixel wide.
			const float strength = glm::smoothstep(1.f, 2.f, pose.pixels_per_texel);
			if(strength > .01f) {
				glUseProgram(state_program);
				glUniform2fv(glGetUniformLocation(state_program, "viewport"), 1, &pose.viewport.x);
				glUniform2fv(glGetUniformLocation(state_program, "map_vertical_clip"), 1, &map_vertical_clip.x);
				glUniform2fv(glGetUniformLocation(state_program, "map_size"), 1, &pose.size.x);
				glUniformMatrix4fv(glGetUniformLocation(state_program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
				glUniform1i(glGetUniformLocation(state_program, "height_grid"), 5);
				glUniform1i(glGetUniformLocation(state_program, "height_sections"), GLint(sections));
				glUniform1f(glGetUniformLocation(state_program, "relief_amount"), displacement);
				glUniform1f(glGetUniformLocation(state_program, "state_strength"), strength);
				glUniform1f(glGetUniformLocation(state_program, "state_half"), state_half);
				glBindVertexArray(state_vao);
				for(int copy = -1; copy <= 1; ++copy) {
					const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
					glUniform2fv(glGetUniformLocation(state_program, "map_center"), 1, &center.x);
					glDrawArrays(GL_TRIANGLES, 0, state_vertices);
					++submissions;
				}
				glUseProgram(program);
			}
		}
		if(ribbon_vertices && borders && ribbon_available && !province_lines_only) {
			// Country borders are EU4's ribbon at every zoom, as in EU4: it keeps its map-space width, so from a distance it
			// narrows with the map and its mipmaps blend the bands, edges and centre into a thin owner-tinted line.
			const float strength = 1.f;
			if(strength > .01f) {
				glUseProgram(ribbon_program);
				glUniform1i(glGetUniformLocation(ribbon_program, "owner_tint"), owner_palette != 0);
				GLint active_unit = 0;
				glGetIntegerv(GL_ACTIVE_TEXTURE, &active_unit);
				glActiveTexture(GL_TEXTURE19);
				glBindTexture(GL_TEXTURE_2D, owner_palette);
				glActiveTexture(GLenum(active_unit));
				glUniform2fv(glGetUniformLocation(ribbon_program, "viewport"), 1, &pose.viewport.x);
				glUniform2fv(glGetUniformLocation(ribbon_program, "map_vertical_clip"), 1, &map_vertical_clip.x);
				glUniform2fv(glGetUniformLocation(ribbon_program, "map_size"), 1, &pose.size.x);
				glUniformMatrix4fv(glGetUniformLocation(ribbon_program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
				glUniform1i(glGetUniformLocation(ribbon_program, "height_grid"), 5);
				glUniform1i(glGetUniformLocation(ribbon_program, "height_sections"), GLint(sections));
				glUniform1f(glGetUniformLocation(ribbon_program, "relief_amount"), displacement);
				glUniform1f(glGetUniformLocation(ribbon_program, "ribbon_strength"), strength);
				glBindVertexArray(ribbon_vao);
				for(int copy = -1; copy <= 1; ++copy) {
					const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
					glUniform2fv(glGetUniformLocation(ribbon_program, "map_center"), 1, &center.x);
					glDrawArrays(GL_TRIANGLES, 0, ribbon_vertices);
					++submissions;
				}
				glUseProgram(program);
			}
		}
		if(!province_lines_only) {
			draw_eu4_strips(state_strips);
			draw_eu4_strips(occupied_strips);
			draw_eu4_strips(sea_strips);
		}
		if(strait_count && borders) {
			// Measured on EU4's Fyn-Sjaelland crossing at about 20.5 px per texel: 18 px dashes every 25.5 px, 14 px
			// wide, a deep red at 0.8 opacity (the texture's alpha).
			const float ppt = pose.pixels_per_texel;
			const glm::vec4 strait_ink(150.f / 255.f, 45.f / 255.f, 55.f / 255.f, .8f);
			glUniform1i(strait_loc, 1);
			glUniform1i(river_segment_loc, 0);
			glUniform1i(river_pass_loc, 0);
			glUniform1i(shade_river_loc, 0);
			glUniform1i(use_river_material_loc, 0);
			glUniform2f(strait_dash_loc, std::max(1.24f * ppt, 3.f), std::max(.88f * ppt, 2.f));
			glUniform1f(width_loc, std::max(.34f * ppt, .6f));
			glUniform4fv(color_loc, 1, &strait_ink.x);
			glBindVertexArray(strait_vao);
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				glUniform2fv(transform_loc, 1, &center.x);
				glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, strait_count);
				++submissions;
			}
			glUniform1i(strait_loc, 0);
		}
		if(selection_vao && selected != selection_built) {
			selection_vertices = selected ? upload_strips(selection_vbo, build_strips(selection_owners, false, selection_half, selected, -1, province_controllers)) : 0;
			selection_built = selected;
		}
		if(selection_program && selected && selection_vertices) {
			glUseProgram(selection_program);
			glUniform2fv(glGetUniformLocation(selection_program, "viewport"), 1, &pose.viewport.x);
			glUniform2fv(glGetUniformLocation(selection_program, "map_vertical_clip"), 1, &map_vertical_clip.x);
			glUniform2fv(glGetUniformLocation(selection_program, "map_size"), 1, &pose.size.x);
			glUniformMatrix4fv(glGetUniformLocation(selection_program, "camera_clip"), 1, GL_FALSE, &pose.clip[0].x);
			glUniform1i(glGetUniformLocation(selection_program, "height_grid"), 5);
			glUniform1i(glGetUniformLocation(selection_program, "height_sections"), GLint(sections));
			glUniform1f(glGetUniformLocation(selection_program, "relief_amount"), displacement);
			glUniform1f(glGetUniformLocation(selection_program, "glow_amount"), .8f + .15f * std::sin(2.5f * pulse_time));
			glUniform4f(glGetUniformLocation(selection_program, "glow_color"), 1.f, .8f, 0.f, 1.f);
			glUniform1f(glGetUniformLocation(selection_program, "glow_lift"), selection_bloom);
			glBindVertexArray(selection_vao);
			for(int copy = -1; copy <= 1; ++copy) {
				const glm::vec2 center = (pos + glm::vec2(float(copy), 0.f)) * pose.size;
				glUniform2fv(glGetUniformLocation(selection_program, "map_center"), 1, &center.x);
				glDrawArrays(GL_TRIANGLES, 0, selection_vertices);
				++submissions;
			}
			glUseProgram(program);
		}
		glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
		if(pose.perspective) glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
		return submissions;
	}
};
}
}
