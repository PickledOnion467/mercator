#pragma once

namespace extension {
namespace {
enum preview_border_kind : unsigned { sea_border, province_border, country_border, coast_border, lake_border,
	selected_province_border, selected_country_border, preview_border_kinds };

constexpr int preview_border_texture_unit = 13;

struct preview_border_style {
	std::array<float, preview_border_kinds> radius;
	std::array<glm::vec4, preview_border_kinds> ink;
};

preview_border_style border_style(float zoom, float terrain) {
	const float scale = std::clamp(.84f + .16f * std::log2(std::max(zoom, 1.f)), .84f, 1.65f);
	const float internal_visibility = std::clamp((zoom - 1.25f) * .55f, 0.f, 1.f);
	const float sea_visibility = std::clamp((zoom - 2.5f) * .27f, 0.f, 1.f);
	preview_border_style style{
		{.35f, .46f, .77f, .62f, .52f, 1.15f, .95f},
		{glm::vec4(.23f, .46f, .57f, .32f * sea_visibility),
		glm::vec4(.12f, .13f, .14f, (.37f - terrain * .10f) * internal_visibility),
		glm::vec4(.12f, .11f, .11f, .54f - terrain * .17f),
		glm::vec4(.13f, .21f, .25f, .58f - terrain * .11f),
		glm::vec4(.13f, .21f, .25f, .47f - terrain * .11f),
		glm::vec4(1.f, .8f, 0.f, .92f),
		glm::vec4(.96f, .67f, .11f, .78f)}
	};
	for(auto& width : style.radius) width *= scale;
	return style;
}
}
}
