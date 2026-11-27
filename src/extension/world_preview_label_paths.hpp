#pragma once
#include <queue>

namespace extension {
namespace {
struct label_grid {
	static constexpr uint32_t missing = UINT32_MAX;
	unsigned step, columns, rows, width, height;

	label_grid(unsigned w, unsigned h)
		: step(std::max(2u, (std::max(w, h) + 1535) / 1536)),
		  columns((w + step - 1) / step), rows((h + step - 1) / step), width(w), height(h) {}
	uint32_t adjacent(uint32_t at, unsigned direction) const {
		switch(direction) {
		case 0: return at % columns == 0 ? at + columns - 1 : at - 1;
		case 1: return at < columns ? missing : at - columns;
		case 2: return at % columns + 1 == columns ? at + 1 - columns : at + 1;
		default: return at / columns + 1 == rows ? missing : at + columns;
		}
	}
	glm::dvec2 relative(uint32_t at, uint32_t origin) const {
		int x = int(at % columns) - int(origin % columns);
		if(x > int(columns) / 2) x -= int(columns);
		if(x < -int(columns) / 2) x += int(columns);
		return {x, int(at / columns) - int(origin / columns)};
	}
	glm::vec2 center(uint32_t at) const {
		const auto x = (at % columns) * step, y = (at / columns) * step;
		return {(.5f * (x + std::min(width, x + step))) / width, (.5f * (y + std::min(height, y + step))) / height};
	}
	uint32_t cell(glm::vec2 uv) const {
		const auto x = unsigned(std::clamp(uv.x * width, 0.f, float(width - 1))) / step;
		const auto y = unsigned(std::clamp(uv.y * height, 0.f, float(height - 1))) / step;
		return y * columns + x;
	}
};

// `water` flags sea and lake provinces by raster id; EU4's names cross water freely (Sweden over the Gulf of Bothnia,
// Novgorod over Ladoga), so it is neutral when an arc is tested against the land.
void build_preview_label_paths(preview_catalog& catalog, unsigned width, unsigned height,
		std::span<const uint16_t> raster, std::span<const uint16_t> territory, std::span<const uint8_t> water = {}) {
	catalog.label_paths.clear();
	catalog.label_points.clear();
	for(auto& country : catalog.countries) country.first_path = country.last_path = 0;
	if(!width || !height || raster.size() != size_t(width) * height) return;
	const label_grid grid(width, height);
	const auto size = grid.columns * grid.rows;
	std::vector<uint16_t> owners(size), clearance(size);
	const auto owner_at = [&](unsigned x, unsigned y) {
		const auto id = raster[size_t(y) * width + x];
		return id < territory.size() ? territory[id] : uint16_t(0);
	};
	for(unsigned y = 0; y < grid.rows; ++y) for(unsigned x = 0; x < grid.columns; ++x) {
		const unsigned a = x * grid.step, b = y * grid.step;
		const unsigned right = std::min(width, a + grid.step) - 1, bottom = std::min(height, b + grid.step) - 1;
		const auto owner = owner_at((a + right) / 2, (b + bottom) / 2);
		if(!owner || owner >= catalog.countries.size()) continue;
		const int matches = int(owner_at(a, b) == owner) + int(owner_at(right, b) == owner) +
			int(owner_at(a, bottom) == owner) + int(owner_at(right, bottom) == owner);
		if(matches >= 2) owners[y * grid.columns + x] = owner;
	}

	std::vector<uint32_t> members;
	members.reserve(size / 2);
	for(uint32_t at = 0; at < size; ++at) if(owners[at]) {
		for(unsigned d = 0; d < 4; ++d) {
			const auto next = grid.adjacent(at, d);
			if(next != label_grid::missing && owners[next] == owners[at]) continue;
			clearance[at] = 1;
			members.push_back(at);
			break;
		}
	}
	for(size_t read = 0; read < members.size(); ++read) {
		const auto at = members[read];
		for(unsigned d = 0; d < 4; ++d) {
			const auto next = grid.adjacent(at, d);
			if(next == label_grid::missing || owners[next] != owners[at] || clearance[next]) continue;
			clearance[next] = uint16_t(clearance[at] + 1);
			members.push_back(next);
		}
	}
	members.clear();

	struct component {
		uint32_t first, last, deepest, index;
		uint16_t owner;
		bool capital;
	};
	std::vector<component> components;
	std::vector<uint32_t> component_at(size);
	for(uint32_t at = 0; at < size; ++at) {
		if(!owners[at] || component_at[at]) continue;
		component body{uint32_t(members.size()), 0, at, uint32_t(components.size() + 1), owners[at], false};
		const auto& country = catalog.countries[body.owner];
		const auto city = country.capital ? grid.cell(country.position) : label_grid::missing;
		members.push_back(at);
		component_at[at] = body.index;
		for(size_t read = body.first; read < members.size(); ++read) {
			const auto here = members[read];
			body.capital |= here == city;
			if(clearance[here] > clearance[body.deepest]) body.deepest = here;
			for(unsigned d = 0; d < 4; ++d) {
				const auto next = grid.adjacent(here, d);
				if(next == label_grid::missing || owners[next] != body.owner || component_at[next]) continue;
				component_at[next] = body.index;
				members.push_back(next);
			}
		}
		body.last = uint32_t(members.size());
		components.push_back(body);
	}
	const auto weight = [](component const& item) {
		const auto area = item.last - item.first;
		// The capital's territory is preferred, as EU4 writes Byzantium on Constantinople's strip, not the Morea.
		return area + (item.capital ? area / 3 : 0);
	};
	std::stable_sort(components.begin(), components.end(), [&](auto const& a, auto const& b) {
		return a.owner == b.owner ? weight(a) > weight(b) : a.owner < b.owner;
	});

	std::vector<float> distance(size, std::numeric_limits<float>::infinity());
	std::vector<uint32_t> parent(size);
	std::vector<glm::vec2> shape;
	std::vector<float> arc;
	// One arc per country over all of its territory, offered before its separate pieces. EU4 lays a name over the
	// whole country: Aragon runs from its mainland across the Balearic Sea towards Sardinia, and Norway sits on the
	// southern bulk of its land rather than along its coast.
	// The pieces joined into one region are those that border a common sea zone, grouped around the country's
	// largest piece: Aragon's mainland, Balearics and Sardinia share the western Mediterranean, while Norway's Iceland
	// shares no sea with its mainland.
	std::vector<uint8_t> in_region(size);
	{
		std::vector<std::vector<uint16_t>> seas(components.size());
		std::vector<uint32_t> slot_of(components.size() + 1);
		for(uint32_t c = 0; c < components.size(); ++c) slot_of[components[c].index] = c;
		const auto water_at = [&](uint32_t cell) -> uint16_t {
			const auto uv = grid.center(cell);
			const auto id = raster[size_t(std::min(unsigned(uv.y * height), height - 1)) * width + std::min(unsigned(uv.x * width), width - 1)];
			return id < water.size() && water[id] ? id : uint16_t(0);
		};
		for(uint32_t c = 0; c < components.size(); ++c) {
			const auto& body = components[c];
			for(const auto at : std::span<const uint32_t>(members).subspan(body.first, body.last - body.first)) {
				if(clearance[at] != 1) continue;
				for(unsigned d = 0; d < 4; ++d) {
					const auto next = grid.adjacent(at, d);
					if(next == label_grid::missing || owners[next] == body.owner) continue;
					if(const auto sea = water_at(next)) seas[c].push_back(sea);
				}
			}
			std::sort(seas[c].begin(), seas[c].end());
			seas[c].erase(std::unique(seas[c].begin(), seas[c].end()), seas[c].end());
		}
		std::vector<uint32_t> group(components.size());
		for(uint32_t c = 0; c < group.size(); ++c) group[c] = c;
		const auto root = [&](uint32_t c) { while(group[c] != c) c = group[c] = group[group[c]]; return c; };
		for(uint32_t a = 0; a < components.size(); ++a)
			for(uint32_t b = a + 1; b < components.size() && components[b].owner == components[a].owner; ++b) {
				std::vector<uint16_t> shared;
				std::set_intersection(seas[a].begin(), seas[a].end(), seas[b].begin(), seas[b].end(), std::back_inserter(shared));
				if(!shared.empty()) group[root(a)] = root(b);
			}
		std::vector<uint32_t> largest(catalog.countries.size(), UINT32_MAX);
		for(uint32_t c = 0; c < components.size(); ++c) {
			auto& best = largest[components[c].owner];
			if(best == UINT32_MAX || components[c].last - components[c].first > components[best].last - components[best].first) best = c;
		}
		for(uint32_t at = 0; at < size; ++at)
			if(owners[at] && component_at[at]) {
				const auto c = slot_of[component_at[at]];
				in_region[at] = root(c) == root(largest[components[c].owner]);
			}
	}
	struct moments {
		uint32_t origin = label_grid::missing;
		double weight = 0., xx = 0., yy = 0., xy = 0.;
		glm::dvec2 sum{};
	};
	std::vector<moments> country_moments(catalog.countries.size());
	for(uint32_t at = 0; at < size; ++at) {
		const auto owner = owners[at];
		if(!owner || owner >= country_moments.size() || !in_region[at]) continue;
		auto& m = country_moments[owner];
		if(m.origin == label_grid::missing) m.origin = at;
		const auto p = grid.relative(at, m.origin);
		const double w = clearance[at];
		m.weight += w;
		m.sum += w * p;
		m.xx += w * p.x * p.x;
		m.yy += w * p.y * p.y;
		m.xy += w * p.x * p.y;
	}
	struct frame { glm::dvec2 mean{}, axis{1., 0.}; std::array<double, 9> m{}; std::array<double, 3> r{}; };
	std::vector<frame> frames(catalog.countries.size());
	for(size_t owner = 1; owner < frames.size(); ++owner) {
		const auto& m = country_moments[owner];
		if(m.weight <= 0.) continue;
		auto& f = frames[owner];
		f.mean = m.sum / m.weight;
		const double sxx = m.xx / m.weight - f.mean.x * f.mean.x, syy = m.yy / m.weight - f.mean.y * f.mean.y;
		const double sxy = m.xy / m.weight - f.mean.x * f.mean.y;
		const double spread = std::sqrt(std::max(0., .25 * (sxx - syy) * (sxx - syy) + sxy * sxy));
		const double major = .5 * (sxx + syy) + spread, minor = .5 * (sxx + syy) - spread;
		const double angle = minor <= 0. || std::sqrt(major / minor) >= 1.25 ? .5 * std::atan2(2. * sxy, sxx - syy) : 0.;
		f.axis = {std::cos(angle), std::sin(angle)};
	}
	std::vector<std::vector<glm::vec2>> country_cells(catalog.countries.size());
	for(uint32_t at = 0; at < size; ++at) {
		const auto owner = owners[at];
		if(!owner || owner >= frames.size() || country_moments[owner].weight <= 0. || !in_region[at]) continue;
		auto& f = frames[owner];
		const glm::dvec2 normal(-f.axis.y, f.axis.x);
		const auto p = grid.relative(at, country_moments[owner].origin) - f.mean;
		const double u = glm::dot(p, f.axis), v = glm::dot(p, normal), w = clearance[at];
		const std::array<double, 3> basis{u * u, u, 1.};
		for(unsigned i = 0; i < 3; ++i) {
			f.r[i] += w * basis[i] * v;
			for(unsigned j = 0; j < 3; ++j) f.m[i * 3 + j] += w * basis[i] * basis[j];
		}
		country_cells[owner].push_back({float(u), float(v)});
	}
	const auto whole_country_path = [&](uint16_t owner) -> bool {
		auto& f = frames[owner];
		auto& cells = country_cells[owner];
		if(cells.size() < 6) return false;
		auto m = f.m;
		auto r = f.r;
		for(unsigned c = 0; c < 3; ++c) {
			unsigned pivot = c;
			for(unsigned k = c + 1; k < 3; ++k) if(std::abs(m[k * 3 + c]) > std::abs(m[pivot * 3 + c])) pivot = k;
			if(std::abs(m[pivot * 3 + c]) < 1e-9) return false;
			for(unsigned j = 0; j < 3; ++j) std::swap(m[c * 3 + j], m[pivot * 3 + j]);
			std::swap(r[c], r[pivot]);
			for(unsigned k = 0; k < 3; ++k) if(k != c) {
				const double factor = m[k * 3 + c] / m[c * 3 + c];
				for(unsigned j = 0; j < 3; ++j) m[k * 3 + j] -= factor * m[c * 3 + j];
				r[k] -= factor * r[c];
			}
		}
		std::vector<float> along(cells.size()), across(cells.size());
		for(size_t i = 0; i < cells.size(); ++i) along[i] = cells[i].x;
		std::sort(along.begin(), along.end());
		const double u0 = along[size_t(.06 * (along.size() - 1))], u1 = along[size_t(.94 * (along.size() - 1))];
		const double chord = u1 - u0;
		if(chord < 3.) return false;
		const double bend = std::clamp(r[0] / m[0], -.34 / chord, .34 / chord), slope = r[1] / m[4], offset = r[2] / m[8];
		for(size_t i = 0; i < cells.size(); ++i) {
			const double u = cells[i].x;
			across[i] = float(cells[i].y - ((bend * u + slope) * u + offset));
		}
		std::sort(across.begin(), across.end());
		const double thickness = (across[size_t(.95 * (across.size() - 1))] - across[size_t(.05 * (across.size() - 1))]) * grid.step;
		const glm::dvec2 normal(-f.axis.y, f.axis.x);
		preview_label_path path{};
		path.whole_country = true;
		// Line height up to 0.45 of the width across the arc (EU4's Kazan measured 0.42, Norway and Sweden about 0.3),
		// centred halfway between the arc's middle and the weight of the land (Aragon sits out over the Balearics,
		// Norway on its southern bulk).
		path.max_line = float(.45 * thickness);
		path.centre_share = float(std::clamp(.5 * (.5 + (0. - u0) / chord), .2, .8));
		path.first_point = uint32_t(catalog.label_points.size());
		constexpr unsigned nodes = 31;
		const auto origin = grid.center(country_moments[owner].origin);
		for(unsigned i = 0; i <= nodes; ++i) {
			const double u = glm::mix(u0, u1, double(i) / nodes);
			const auto cellsat = f.mean + u * f.axis + ((bend * u + slope) * u + offset) * normal;
			catalog.label_points.push_back(origin + glm::vec2(float(cellsat.x * grid.step / width), float(cellsat.y * grid.step / height)));
		}
		path.point_count = nodes + 1;
		path.interior = catalog.label_points[path.first_point + nodes / 2];
		path.land_texels = uint32_t(cells.size()) * grid.step * grid.step;
		catalog.label_paths.push_back(path);
		cells.clear();
		cells.shrink_to_fit();
		return true;
	};
	for(const auto& body : components) {
		auto& country = catalog.countries[body.owner];
		if(country.last_path > country.first_path && country.last_path - country.first_path >= 7) continue;
		if(country.first_path == country.last_path) {
			country.first_path = uint32_t(catalog.label_paths.size());
			whole_country_path(body.owner);
		}
		const auto regional = std::span<const uint32_t>(members).subspan(body.first, body.last - body.first);
		preview_label_path path{grid.center(body.deepest), uint32_t(catalog.label_points.size()), 0,
			uint32_t(regional.size()) * grid.step * grid.step};
		if(regional.size() >= 6) {
			glm::dvec2 mean{}, squares{};
			double mixed = 0.;
			for(const auto at : regional) {
				const auto p = grid.relative(at, body.deepest);
				mean += p;
				squares += p * p;
				mixed += p.x * p.y;
			}
			const double n = double(regional.size());
			mean /= n;
			squares = squares / n - mean * mean;
			mixed = mixed / n - mean.x * mean.y;
			// EU4 sets a name level when its territory is about as wide as it is long (Novgorod in the live Baltic view,
			// 254 x 248 texels): below an elongation of 1.25 the axis is horizontal.
			const double spread = std::sqrt(std::max(0., .25 * (squares.x - squares.y) * (squares.x - squares.y) + mixed * mixed));
			const double major = .5 * (squares.x + squares.y) + spread, minor = .5 * (squares.x + squares.y) - spread;
			const bool elongated = minor <= 0. || std::sqrt(major / minor) >= 1.25;
			const auto angle = elongated ? .5 * std::atan2(2. * mixed, squares.x - squares.y) : 0.;
			const glm::dvec2 axis(std::cos(angle), std::sin(angle));
			const auto along = [&](uint32_t at) { return glm::dot(grid.relative(at, body.deepest), axis); };
			const auto extents = std::minmax_element(regional.begin(), regional.end(),
				[&](uint32_t a, uint32_t b) { return along(a) < along(b); });
			const auto lo = along(*extents.first), span = along(*extents.second) - lo;
			if(span >= 3.) {
				std::array<uint32_t, 2> ends{*extents.first, *extents.second};
				std::array<double, 2> best{0., 0.};
				for(const auto at : regional) {
					const auto t = (along(at) - lo) / span;
					for(unsigned side = 0; side < 2; ++side) {
						const auto from_end = side ? 1. - t : t;
						if(from_end > .29) continue;
						const double rating = clearance[at] - 9. * std::abs(from_end - .14);
						if(rating > best[side]) { best[side] = rating; ends[side] = at; }
					}
				}
				// EU4 bends a name with the shape of the whole territory. Offer first one arc: the quadratic
				// v = a u^2 + b u + c in the principal-axis frame, least-squares over the component's cells weighted by
				// their distance from its edge. It is kept when it lies on the country's land apart from water;
				// otherwise the route below is used.
				{
					const glm::dvec2 normal(-axis.y, axis.x);
					std::array<double, 9> m{};
					std::array<double, 3> r{};
					for(const auto at : regional) {
						const auto p = grid.relative(at, body.deepest) - mean;
						const double u = glm::dot(p, axis), v = glm::dot(p, normal), w = double(clearance[at]);
						const std::array<double, 3> basis{u * u, u, 1.};
						for(unsigned i = 0; i < 3; ++i) {
							r[i] += w * basis[i] * v;
							for(unsigned j = 0; j < 3; ++j) m[i * 3 + j] += w * basis[i] * basis[j];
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
					// EU4's names reach most of the way across the territory: the arc runs between the 6th and 94th
					// percentiles of the cells along the axis.
					std::vector<double> reach;
					reach.reserve(regional.size());
					for(const auto at : regional) reach.push_back(glm::dot(grid.relative(at, body.deepest) - mean, axis));
					std::sort(reach.begin(), reach.end());
					const double u0 = reach[size_t(.06 * (reach.size() - 1))], u1 = reach[size_t(.94 * (reach.size() - 1))];
					const double chord = u1 - u0;
					if(solved && chord >= 3.) {
						const double bend = std::clamp(r[0] / m[0], -.34 / chord, .34 / chord);
						const double slope = r[1] / m[4], offset = r[2] / m[8];
						constexpr unsigned nodes = 31;
						std::array<glm::vec2, nodes + 1> points{};
						unsigned on_land = 0, foreign = 0;
						for(unsigned i = 0; i <= nodes; ++i) {
							const double u = glm::mix(u0, u1, double(i) / nodes);
							const double v = (bend * u + slope) * u + offset;
							const auto cells = mean + u * axis + v * normal;
							points[i] = grid.center(body.deepest) + glm::vec2(float(cells.x * grid.step / width), float(cells.y * grid.step / height));
							auto wrapped = points[i];
							wrapped.x -= std::floor(wrapped.x);
							if(wrapped.y < 0.f || wrapped.y >= 1.f) { ++foreign; continue; }
							const auto id = raster[size_t(std::min(unsigned(wrapped.y * height), height - 1)) * width +
								std::min(unsigned(wrapped.x * width), width - 1)];
							if(owners[grid.cell(wrapped)] == body.owner) ++on_land;
							else if(!(id < water.size() && water[id]) && !(id < catalog.lakes.size() && catalog.lakes[id])) ++foreign;
						}
						// Water is neutral: of the samples on land, 80% must be the country's, and the country's land must
						// hold at least 40% of the arc so a name does not drift out to sea.
						if(on_land * 5 >= (on_land + foreign) * 4 && on_land * 5 >= (nodes + 1) * 2) {
							auto arc_path = path;
							arc_path.first_point = uint32_t(catalog.label_points.size());
							arc_path.point_count = nodes + 1;
							catalog.label_points.insert(catalog.label_points.end(), points.begin(), points.end());
							catalog.label_paths.push_back(arc_path);
							path.first_point = uint32_t(catalog.label_points.size());
						}
					}
				}
				using candidate = std::pair<float, uint32_t>;
				std::priority_queue<candidate, std::vector<candidate>, std::greater<>> frontier;
				const auto heuristic = [&](uint32_t at) { return float(glm::length(grid.relative(at, ends[1]))); };
				distance[ends[0]] = 0.f;
				frontier.emplace(heuristic(ends[0]), ends[0]);
				const auto margin = std::min(14.f, float(clearance[body.deepest]));
				while(!frontier.empty()) {
					const auto [estimate, here] = frontier.top();
					frontier.pop();
					if(here == ends[1]) break;
					if(estimate > distance[here] + heuristic(here) + .0001f) continue;
					const auto is_member = [&](uint32_t at) { return at != label_grid::missing && component_at[at] == body.index; };
					const auto visit = [&](uint32_t next, float length) {
						if(!is_member(next)) return;
						const auto gap = 1.f + clearance[next];
						const auto cost = distance[here] + length * (1.f + margin / (gap * gap));
						if(cost >= distance[next]) return;
						distance[next] = cost;
						parent[next] = here;
						frontier.emplace(cost + heuristic(next), next);
					};
					for(unsigned d = 0; d < 4; ++d) {
						const auto adjacency = grid.adjacent(here, d);
						visit(adjacency, 1.f);
						const auto next_side = (d + 1) % 4;
						if(is_member(adjacency) && is_member(grid.adjacent(here, next_side)))
							visit(grid.adjacent(adjacency, next_side), 1.41421356f);
					}
				}
				shape.clear();
				if(std::isfinite(distance[ends[1]])) {
					for(auto at = ends[1];; at = parent[at]) {
						auto location = grid.center(at);
						if(!shape.empty()) location.x += std::round(shape.back().x - location.x);
						shape.push_back(location);
						if(at == ends[0]) break;
					}
				}
				std::reverse(shape.begin(), shape.end());
				if(shape.size() >= 4) {
					// Smooth the route before resampling it at even world distances.
					std::array<glm::vec2, 3> window{shape[0], shape[0], shape[1]};
					for(size_t i = 1; i + 1 < shape.size(); ++i) {
						window = {window[1], window[2], shape[i + 1]};
						shape[i] = (window[0] + 2.f * window[1] + window[2]) * .25f;
					}
					arc.assign(shape.size(), 0.f);
					for(size_t i = 1; i < shape.size(); ++i)
						arc[i] = arc[i - 1] + glm::length((shape[i] - shape[i - 1]) * glm::vec2(width, height));
					const auto nodes = unsigned(std::clamp(arc.back() / (grid.step * 1.5f), 4.f, 31.f));
					size_t cursor = 1;
					for(unsigned i = 0; i <= nodes; ++i) {
						const auto t = arc.back() * i / nodes;
						while(cursor + 1 < arc.size() && arc[cursor] < t) ++cursor;
						const auto length = arc[cursor] - arc[cursor - 1];
						catalog.label_points.push_back(length > 0.f ?
							glm::mix(shape[cursor - 1], shape[cursor], (t - arc[cursor - 1]) / length) : shape[cursor]);
					}
					path.point_count = nodes + 1;
				}
			}
		}
		catalog.label_paths.push_back(path);
		country.last_path = uint32_t(catalog.label_paths.size());
	}
}
}
}
