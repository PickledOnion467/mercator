#pragma once

namespace extension {
struct preview_foliage {
	glm::vec2 position;
	unsigned model;
	float rotation;
	uint16_t province;
	uint8_t species;
	bool unpainted;
};

struct preview_foliage_tiles {
	static constexpr int columns = 64, rows = 32;
	std::array<uint32_t, columns * rows + 1> offsets{};

	void partition(std::vector<preview_foliage>& trees) {
		const auto cell = [](glm::vec2 uv) {
			return int(uv.x * columns) + columns * int(uv.y * rows);
		};
		offsets.fill(0);
		for(const auto& tree : trees) ++offsets[cell(tree.position) + 1];
		for(size_t i = 1; i < offsets.size(); ++i) offsets[i] += offsets[i - 1];
		auto next = offsets;
		std::vector<preview_foliage> ordered(trees.size());
		for(const auto& tree : trees) ordered[next[cell(tree.position)]++] = tree;
		trees.swap(ordered);
	}

	template<class Visitor>
	unsigned visit(std::span<const preview_foliage> trees, glm::vec2 low, glm::vec2 high, Visitor visit_tree) const {
		const int left = int(std::floor(low.x * columns));
		const int right = std::min(left + columns - 1, int(std::floor(high.x * columns)));
		const int top = std::max(0, int(std::floor(low.y * rows)));
		const int bottom = std::min(rows - 1, int(std::floor(high.y * rows)));
		unsigned candidates = 0;
		for(int y = top; y <= bottom; ++y) for(int x = left; x <= right; ++x) {
			const int column = (x % columns + columns) % columns;
			const int cell = y * columns + column;
			const auto bucket = trees.subspan(offsets[cell], offsets[cell + 1] - offsets[cell]);
			candidates += unsigned(bucket.size());
			for(const auto& tree : bucket) visit_tree(tree);
		}
		return candidates;
	}
};

struct preview_foliage_calendar {
	struct transition { int first = 0, last = 0; };
	std::array<transition, 8> dates{};
	bool loaded = false;

	static int day_of_year(unsigned month, unsigned day) {
		constexpr std::array<int, 13> starts{0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
		if(month < 1 || month > 12 || day < 1 || day > unsigned(starts[month] - starts[month - 1]) + (month == 2 ? 1u : 0u))
			return -1;
		return starts[month - 1] + std::min(int(day), starts[month] - starts[month - 1]) - 1;
	}

	float column(sys::year_month_day date) const {
		if(!loaded) return 0.f;
		const int at = day_of_year(date.month, date.day);
		if(at < 0) return 0.f;
		int closest = 366;
		float column = 0.f;
		for(int i = 0; i < int(dates.size()); ++i) {
			const int span = (dates[i].last - dates[i].first + 365) % 365;
			const int day = (at - dates[i].first + 365) % 365;
			if(day < closest) {
				closest = day;
				const float progress = span ? std::min(1.f, float(day) / span) : 1.f;
				const int previous = (i + int(dates.size()) - 1) % int(dates.size());
				column = previous + progress;
			}
		}
		return column;
	}
};

inline constexpr unsigned preview_foliage_lod_count = 5;
inline unsigned preview_foliage_lod_for(float diameter_pixels) {
	constexpr std::array thresholds{185.f, 95.f, 45.f, 20.f};
	return unsigned(std::count_if(thresholds.begin(), thresholds.end(),
		[=](float threshold) { return diameter_pixels < threshold; }));
}

struct preview_foliage_target {
	std::wstring_view name;
	glm::vec2 center;
};
inline constexpr std::array preview_foliage_targets{
	preview_foliage_target{L"scandinavia", {.553f, .160f}}, preview_foliage_target{L"central-europe", {.535f, .257f}},
	preview_foliage_target{L"russia", {.602f, .190f}}, preview_foliage_target{L"siberia", {.720f, .160f}},
	preview_foliage_target{L"canada", {.238f, .244f}}, preview_foliage_target{L"amazon", {.323f, .635f}},
	preview_foliage_target{L"southeast-asia", {.810f, .668f}}, preview_foliage_target{L"japan", {.8753f, .3976f}},
	preview_foliage_target{L"tropical-africa", {.534f, .675f}}};

struct preview_foliage_draw {
	unsigned candidates = 0, instances = 0;
	uint64_t triangles = 0;
	std::array<unsigned, preview_foliage_lod_count> lod{};
};
}
