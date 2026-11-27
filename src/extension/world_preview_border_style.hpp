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

inline float province_close_alpha = .7f;

preview_border_style border_style(float zoom, float terrain, float pixels_per_texel, bool vanilla_overview, bool graded = false) {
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
	// Close in, EU4 outlines land against sea and lakes with a thin near-black line. In a live view of Denmark at about
	// 21 px per map texel, four shore transects fell from about 48 to 16-20 luma over about 4 px (FWHM), the
	// darkening of a near-black ink at about 0.67 opacity. The overview tapers below still apply.
	const float close_shore = glm::smoothstep(2.f, 6.f, pixels_per_texel);
	for(const auto kind : {coast_border, lake_border})
		style.ink[kind] = glm::mix(style.ink[kind], glm::vec4(.02f, .02f, .03f, .76f - terrain * .11f), close_shore);
	// Province lines close in are near-black too. Transects of EU4's live views gave a core falling to 0.32-0.38 of
	// the land's luma (Vestjylland-Kolding: 42 to 13; Teruel-Calatayud: 43 to 16; core RGB (24,11,15) over
	// (58,37,43)) and a full width at half depth of about 4.0 px at 21.6 px/texel (0.185 texels).
	style.ink[province_border] = glm::mix(style.ink[province_border], glm::vec4(.02f, .02f, .03f, (province_close_alpha - terrain * .1f) * internal_visibility), close_shore);
	if(vanilla_overview) {
		// At overview scale the raster fill carries the edge and the stroke adds only a faint line. The tapers
		// toward the close style are calibrated twice: the lobby overview (0.84 zoom) and the registered live
		// Baltic view (1.55 px/texel), where EU4's country and coast contrasts were 16 and 6 luma levels.
		const float fill_edge = 1.f - terrain;
		const float country_overview = fill_edge * (1.f - glm::smoothstep(.72f, 5.4f, pixels_per_texel));
		const float coast_overview = fill_edge * (1.f - glm::smoothstep(.72f, 5.8f, pixels_per_texel));
		style.ink[country_border].a = glm::mix(style.ink[country_border].a, .025f, country_overview);
		style.ink[coast_border].a = glm::mix(style.ink[coast_border].a, .013f, coast_overview);
		// Closer in, EU4's international edges read heavier than internal province lines; from 2 to 3 px/texel
		// the country stroke is held at least 15% more opaque than the province stroke.
		style.ink[country_border].a = std::max(style.ink[country_border].a,
			style.ink[province_border].a * 1.15f * glm::smoothstep(2.f, 3.f, pixels_per_texel));
		const float local = glm::smoothstep(2.5f, 5.5f, zoom);
		const float close_width = glm::smoothstep(1.25f, 2.5f, zoom);
		// Sea-zone lines: faint at the lobby overview; in the Baltic view EU4's are about 3 px wide at 9 luma
		// levels. That width and opacity hold through the blend into the close style.
		style.radius[sea_border] = glm::mix(glm::mix(1.55f, .9f, close_width), style.radius[sea_border], local);
		const auto overview_ink = glm::mix(glm::vec4(.01f, .04f, .07f, .010f), glm::vec4(.08f, .10f, .17f, .10f), close_width);
		style.ink[sea_border] = glm::mix(overview_ink, style.ink[sea_border], local);
		style.ink[sea_border].a = std::max(style.ink[sea_border].a, .10f * close_width);
	}
	// EU4's scene grading (Levels 0.04-0.8) stretches contrast by about 1.3x; the stroke calibrations above
	// were measured without it, so ordinary strokes are scaled back when the grading pass runs.
	if(graded)
		for(const auto kind : {sea_border, province_border, country_border, coast_border, lake_border}) style.ink[kind].a *= .8f;
	for(auto& width : style.radius) width *= scale;
	// The shore line keeps a width in map space, about 0.095 texels each side of the shore (2 px at 21 px/texel).
	for(const auto kind : {coast_border, lake_border})
		style.radius[kind] = std::max(style.radius[kind], .095f * pixels_per_texel);
	// Province lines keep EU4's map-space width close in: half of 0.185 texels each side.
	style.radius[province_border] = std::max(style.radius[province_border], .135f * pixels_per_texel);
	return style;
}
}
}
