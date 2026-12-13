#pragma once
#ifdef MERCATOR_EU4_PREVIEW
#include "world_preview_reference.hpp"
#include "world_preview_terrain_assets.hpp"
#endif

namespace extension {
namespace {
#ifdef MERCATOR_EU4_PREVIEW
std::optional<glm::ivec2> parity_capture_size() {
	char* requested = nullptr;
	size_t length = 0;
	if(_dupenv_s(&requested, &length, "MERCATOR_PARITY_SIZE") != 0 || !requested) return std::nullopt;
	const std::unique_ptr<char, decltype(&std::free)> setting(requested, std::free);
	const std::string_view text(setting.get(), length - 1);
	const auto split = text.find('x');
	if(split == text.npos) throw std::invalid_argument("MERCATOR_PARITY_SIZE expects WIDTHxHEIGHT");
	glm::ivec2 size{};
	const auto w = std::from_chars(text.data(), text.data() + split, size.x);
	const auto h = std::from_chars(text.data() + split + 1, text.data() + text.size(), size.y);
	if(w.ec != std::errc{} || h.ec != std::errc{} || w.ptr != text.data() + split || h.ptr != text.data() + text.size() ||
			size.x < 640 || size.x > 4096 || size.y < 360 || size.y > 2160)
		throw std::invalid_argument("MERCATOR_PARITY_SIZE is outside the supported capture bounds");
	return size;
}

class parity_framebuffer {
	GLuint framebuffer = 0;
	std::array<GLuint, 2> buffers{};

public:
	~parity_framebuffer() {
		if(!framebuffer) return;
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDeleteFramebuffers(1, &framebuffer);
		glDeleteRenderbuffers(GLsizei(buffers.size()), buffers.data());
	}

	template<class Preview>
	void resize(Preview& view, glm::ivec2 size) {
		const auto buffer_height = size.y + view.dock();
		GLint limit = 0;
		glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &limit);
		if(size.x > limit || buffer_height > limit) throw std::runtime_error("Parity capture exceeds the renderbuffer limit");
		glGenFramebuffers(1, &framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
		glGenRenderbuffers(GLsizei(buffers.size()), buffers.data());
		glBindRenderbuffer(GL_RENDERBUFFER, buffers[0]);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.x, buffer_height);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, buffers[0]);
		glBindRenderbuffer(GL_RENDERBUFFER, buffers[1]);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.x, buffer_height);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, buffers[1]);
		glBindRenderbuffer(GL_RENDERBUFFER, 0);
		if(glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			throw std::runtime_error("Cannot allocate the parity capture framebuffer");
		view.width = size.x;
		view.height = size.y;
	}
};

class preview_frame_timer {
	GLuint query = 0;

public:
	preview_frame_timer() { glGenQueries(1, &query); }
	~preview_frame_timer() { glDeleteQueries(1, &query); }
	preview_frame_timer(preview_frame_timer const&) = delete;
	preview_frame_timer& operator=(preview_frame_timer const&) = delete;

	template<class Preview, class Before = std::nullptr_t>
	std::pair<double, double> measure(Preview& view, Before before_draw = nullptr) const {
		view.draw();
		glFinish();
		double submit = 0., gpu = 0.;
		constexpr int frames = 6;
		for(int frame = 0; frame < frames; ++frame) {
			if constexpr(!std::is_same_v<Before, std::nullptr_t>) before_draw(frame);
			glBeginQuery(GL_TIME_ELAPSED, query);
			const auto before = std::chrono::steady_clock::now();
			view.draw();
			submit += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
			glEndQuery(GL_TIME_ELAPSED);
			GLuint64 nanos = 0;
			glGetQueryObjectui64v(query, GL_QUERY_RESULT, &nanos);
			gpu += double(nanos) / 1'000'000.;
		}
		return std::pair{submit / frames, gpu / frames};
	}
};

template<class Preview>
void benchmark_refraction_motion(Preview& view, std::filesystem::path const& directory) {
	if(!view.use_water_refraction || !view.refraction.tile)
		throw std::runtime_error("Refraction motion benchmark needs MERCATOR_WATER_REFRACTION=1 and the underwater tile");
	std::ofstream out(directory / "moving.tsv");
	out.imbue(std::locale::classic());
	out << "refraction\tcamera_motion\tframes_rebuilding_target\tcpu_submit_ms\tgpu_ms\n";
	const preview_frame_timer timer;
	const auto center = view.state.map_state.pos;
	for(bool enabled : {false, true}) {
		view.use_water_refraction = enabled;
		view.state.map_state.pos = center;
		view.draw();
		for(bool moving : {false, true}) {
			const auto passes = view.refraction.passes;
			const auto [cpu, gpu] = timer.measure(view, [&](int frame) {
				if(moving) view.state.map_state.pos.x = glm::mod(center.x + float(frame + 1) * .0005f, 1.f);
			});
			out << enabled << '\t' << moving << '\t' << view.refraction.passes - passes << '\t' << cpu << '\t' << gpu << '\n';
		}
	}
	view.state.map_state.pos = center;
	if(!out) throw std::runtime_error("Cannot write refraction motion benchmark");
}

template<class Preview>
void capture_static_map_modes(Preview& view, std::filesystem::path const& directory, preview_frame_timer const& timer) {
	std::filesystem::create_directories(directory);
	std::ofstream modes(directory / "static-modes.tsv");
	modes.imbue(std::locale::classic());
	modes << "frame\tmode\twidth\theight\tcpu_submit_ms\tgpu_ms\n";
	view.perspective_view = view.raised_terrain = view.captions = view.sites = false;
	view.show_rivers = view.outlines = false;
	view.fit();
	for(unsigned id = 0; id < preview_map_mode_names.size(); ++id) {
		const std::wstring label(preview_map_mode_names[id]);
		auto name = label;
		for(auto& c : name) {
			if(c == L' ') c = L'-';
			else if(c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
		}
		view.select_map_mode(preview_map_mode(id));
		view.terrain_mix = view.terrain ? 1.f : 0.f;
		const auto [submit, gpu] = timer.measure(view);
		view.capture(directory / (name + L".bmp"));
		modes << simple_fs::native_to_utf8(name) << '\t' << simple_fs::native_to_utf8(label) << '\t'
			<< view.width << '\t' << view.height << '\t' << submit << '\t' << gpu << '\n';
	}
	if(!modes) throw std::runtime_error("Cannot write static map mode capture metrics");
}

template<class Preview>
void capture_mod_graphics(Preview& view, imported_eu4 const& imported, std::filesystem::path const& output, std::ostream& report) {
	const auto& catalog = view.data.catalog;
	const auto& map = imported.snapshot.map;
	const auto& raster = view.state.map_state.map_data;
	const auto source = [&](char const* key, std::filesystem::path const& path, bool loaded) {
		report << key << "_loaded=" << loaded << " path=" << mercator::eu4::display_path(path) << '\n';
	};
	source("world_normal", catalog.asset(L"map/world_normal.bmp"), bool(view.ground_textures[0]));
	source("atlas_normal", catalog.asset(L"map/terrain/atlas_normal0.dds"), bool(view.ground_textures[3]));
	source("water_color", catalog.asset(L"map/terrain/colormap_water.dds"), bool(view.map_layers[1]));
	source("water_normal", catalog.asset(L"map/terrain/waternormal.bmp"), bool(view.wave_normal));
	source("water_noise", catalog.asset(L"map/terrain/fractal_noise.tga"), bool(view.wave_noise));
	source("water_reflection", catalog.asset(L"map/terrain/reflection.dds"), bool(view.reflection));
	source("map_font", view.labels.atlas_source(), view.labels.uses_installed_font());

	const auto save = [&](std::wstring_view suffix) {
		view.capture(output.parent_path() / (output.stem().wstring() + L"-" + std::wstring(suffix) + L".bmp"));
	};
	const auto patch = [&] {
		view.draw();
		std::array<uint8_t, 32 * 32 * 4> pixels{};
		glReadPixels(view.width / 2 - 16, view.dock() + view.height / 2 - 16, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		return pixels;
	};
	const glm::vec2 middle(view.width * .5f, view.height * .5f);
	view.select_map_mode(preview_map_mode::political);
	view.terrain_mix = 0.f;
	view.perspective_view = view.raised_terrain = view.light_terrain = view.animate_water = true;
	view.show_ground_objects = view.sites = view.captions = false;
	auto& camera = view.state.map_state;
	camera.zoom = 15.f;
	uint16_t water = 0;
	glm::vec2 sea_anchor{};
	for(uint16_t id = 1; id < imported.map_to_source.size(); ++id) {
		auto const& p = map.provinces[imported.map_to_source[id]];
		if(!p.sea || p.lake || (water && p.pixel_count <= map.provinces[imported.map_to_source[water]].pixel_count)) continue;
		const auto x = unsigned(p.centroid_x), y = unsigned(p.centroid_y);
		if(x < 6 || y < 6 || x + 6 >= map.width || y + 6 >= map.height) continue;
		const auto owns = [&](unsigned px, unsigned py) { return raster.province_id_map[size_t(py) * map.width + px] == id; };
		if(!owns(x, y) || !owns(x - 6, y) || !owns(x + 6, y) || !owns(x, y - 6) || !owns(x, y + 6)) continue;
		water = id;
		sea_anchor = {(x + .5f) / map.width, (y + .5f) / map.height};
	}
	if(water) {
		view.pin_anchor(sea_anchor, middle);
		view.set_visual_time(std::chrono::seconds(2));
		const auto at_two = patch();
		save(L"water");
		view.set_visual_time(std::chrono::seconds(9));
		const auto at_nine = patch();
		save(L"water-later");
		const auto reflection = std::exchange(view.reflection, 0);
		const auto flat_reflection = patch();
		view.reflection = reflection;
		const preview_frame_timer timer;
		const auto [submit, gpu] = timer.measure(view);
		report << "water_cpu_submit_ms=" << submit << " water_gpu_ms=" << gpu << '\n';
		report << "water_province=" << imported.map_to_source[water]
			<< " water_picked=" << (view.pick(int(middle.x), int(middle.y)) == water)
			<< " water_animates=" << (at_two != at_nine)
			<< " reflection_visible=" << (flat_reflection != at_nine) << '\n';
	} else {
		report << "water_probe=unavailable\n";
	}

	view.set_visual_time({});
	view.captions = view.captions_loaded;
	std::vector<unsigned> countries;
	for(unsigned i = 1; i < catalog.countries.size(); ++i)
		if(catalog.countries[i].has_label_anchor) countries.push_back(i);
	std::ranges::stable_sort(countries, [&](unsigned left, unsigned right) {
		return catalog.countries[left].owned > catalog.countries[right].owned;
	});
	bool label_captured = false;
	for(auto i : std::span(countries).first(std::min<size_t>(countries.size(), 12))) {
		camera.zoom = 7.f;
		view.pin_anchor(catalog.countries[i].label_anchor, middle);
		view.draw();
		if(view.labels.records().empty()) continue;
		const auto count = view.labels.records().size();
		report << "visible_country_labels=" << count << " label_glyphs=" << view.labels.glyph_ink().size() << '\n';
		save(L"font-on");
		view.captions = false;
		view.draw();
		save(L"font-off");
		label_captured = true;
		break;
	}
	if(!label_captured) report << "visible_country_labels=0\n";

	view.captions = false;
	view.terrain = true;
	view.terrain_mix = 1.f;
	camera.zoom = 45.f;
	for(auto const& site : catalog.sites) {
		if(site.type != preview_site_type::city || site.model >= catalog.models.size()) continue;
		view.pin_anchor(site.position, middle);
		view.sites = false;
		const auto no_site = patch();
		view.sites = true;
		const auto with_site = patch();
		if(no_site == with_site || !view.models.ready(site.model) ||
				view.pick(int(middle.x), int(middle.y)) != imported.source_to_map[site.original_id]) continue;
		auto const& model = catalog.models[site.model];
		report << "site_model=" << mercator::eu4::display_path(model.path) << " site_scale=" << model.scale
			<< " site_province=" << site.original_id << " site_visible=1\n";
		save(L"site-on");
		view.sites = false;
		view.draw();
		save(L"site-off");
		return;
	}
	report << "site_probe=unavailable\n";
}

template<class Preview>
void verify_preview_map_edges(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory = {}) {
	auto& camera = view.state.map_state;
	const auto position = camera.pos;
	const auto zoom = camera.zoom;
	const bool perspective = view.perspective_view;
	const bool raised = view.raised_terrain;
	const bool outlines = view.outlines;
	const bool rivers = std::exchange(view.show_rivers, false);
	const auto selection = view.selected;
	const auto country = std::exchange(view.country, 0);
	const bool clipping = view.clip_map_edges;
	const int cx = view.width / 2, cy = view.height / 2;
	const glm::vec2 size(camera.map_data.size_x, camera.map_data.size_y);
	std::ofstream manifest;
	std::optional<preview_frame_timer> timer;
	if(!directory.empty()) {
		manifest.open(directory / "map-edges.tsv");
		if(!manifest) throw std::runtime_error("Cannot open map edge manifest");
		timer.emplace();
		manifest << "view\tlegacy_outside_pixels\tfixed_outside_pixels\tinside_outline_pixels\twest_original_id\teast_original_id"
			"\tscreen_x\tscreen_y\tpitch_degrees\tdisplacement\tlegacy_gpu_ms\tfixed_gpu_ms\n";
	}
	struct pole { wchar_t const* name; float x, v; unsigned original; };
	struct view_mode { wchar_t const* prefix; float zoom; bool perspective; };
	constexpr std::array poles{pole{L"north", 93.f, 0.f, 1810u}, pole{L"south", 196.f, 1.f, 1723u}};
	constexpr std::array modes{view_mode{L"", 1.15f, false}, view_mode{L"raised-", 3.3f, false},
		view_mode{L"tilted-", 6.4f, true}, view_mode{L"tilted-steep-", 9.5f, true}};
	view.raised_terrain = true;
	for(const auto& mode : modes) for(const auto& edge : poles) {
		camera.zoom = mode.zoom;
		view.perspective_view = mode.perspective;
		camera.pos = {edge.x / size.x, edge.v};
		view.selected = imported.source_to_map.at(edge.original);
		const auto pose = view.camera_pose();
		const auto height = view.terrain_amount();
		if((mode.zoom > 3.f && height <= 0.f) || (mode.perspective && pose.sine <= 0.f))
			throw std::runtime_error("Map edge test did not activate its requested terrain or pitch");
		const auto point = view.screen(edge.x / size.x, edge.v, pose);
		const auto name = std::wstring(mode.prefix) + edge.name;
		constexpr int side = 16;
		using pixels = std::array<std::array<uint8_t, 4>, side * side>;
		const int left = point.x - side / 2, top = point.y - side / 2;
		if(left < 0 || top < 0 || left + side > view.width || top + side > view.height)
			throw std::runtime_error("Map edge sample outside the viewport");
		const auto sample = [&](preview_surface_probe probe = preview_surface_probe::none) {
			pixels patch{};
			view.draw(nullptr, probe);
			glReadPixels(left, view.dock() + view.height - top - side, side, side, GL_RGBA, GL_UNSIGNED_BYTE, patch.data());
			return patch;
		};
		const auto footprint = sample(preview_surface_probe::province);
		view.outlines = false;
		const auto no_outline = sample();
		view.outlines = true;
		view.clip_map_edges = false;
		const auto legacy = sample();
		const auto legacy_gpu = timer ? timer->measure(view).second : 0.;
		if(manifest.is_open()) view.capture(directory / (name + L"-legacy.bmp"));
		view.clip_map_edges = true;
		const auto clipped = sample();
		const auto clipped_gpu = timer ? timer->measure(view).second : 0.;
		if(manifest.is_open()) view.capture(directory / (name + L"-clipped.bmp"));
		unsigned legacy_outside = 0, clipped_outside = 0, inside = 0, exterior = 0;
		for(unsigned n = 0; n < footprint.size(); ++n) {
			// The province pass puts the compact ID in R/G and zero in B. The clear color has nonzero B.
			if(footprint[n][2] == 0) {
				if(legacy[n] != clipped[n]) throw std::runtime_error("Clipping changed an interior border pixel");
				inside += clipped[n] != no_outline[n];
			} else {
				++exterior;
				legacy_outside += legacy[n] != no_outline[n];
				clipped_outside += clipped[n] != no_outline[n];
			}
		}
		const auto pitch = std::asin(pose.sine) * 57.2957795f;
		if(manifest.is_open()) manifest << simple_fs::native_to_utf8(name) << '\t' << legacy_outside << '\t' << clipped_outside
			<< '\t' << inside << "\t0\t0\t" << point.x << '\t' << point.y << '\t' << pitch << '\t' << height
			<< '\t' << legacy_gpu << '\t' << clipped_gpu << '\n';
		// The unclipped spill comes from the fitted sea contour; where EU4's border0 strips replace it (they follow the
		// province edges, so they end at the map edge) there is nothing to spill.
		const bool contour_sea = !view.boundaries.eu4_strips_drawn(preview_boundaries::sea_strips);
		if((mode.zoom < 3.f && contour_sea && !legacy_outside) || clipped_outside || !inside || !exterior)
			throw std::runtime_error("Polar border clipping failed at " + simple_fs::native_to_utf8(name) +
				" (legacy=" + std::to_string(legacy_outside) + ", clipped=" + std::to_string(clipped_outside) +
				", inside=" + std::to_string(inside) + ", exterior=" + std::to_string(exterior) + ")");
	}
	for(const auto& mode : {modes.front(), modes[2]}) {
		camera.zoom = mode.zoom;
		view.perspective_view = mode.perspective;
		// This raster row has both sea provinces across several screen footprints at the seam.
		view.pin_anchor({0.f, 105.5f / size.y}, {cx + .5f, cy + .5f});
		view.selected = imported.source_to_map.at(1444);
		const auto name = std::wstring(mode.prefix) + L"date-line";
		view.draw();
		if(manifest.is_open()) view.capture(directory / (name + L"-border.bmp"));
		view.draw(nullptr, preview_surface_probe::province);
		for(const auto& [dx, original] : {std::pair{-3, 1444u}, std::pair{3, 1445u}}) {
			const auto cpu = view.pick(cx + dx, cy);
			std::array<uint8_t, 4> pixel{};
			glReadPixels(cx + dx, view.dock() + view.height - cy - 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
			const auto gpu = unsigned(pixel[0]) + 256u * pixel[1];
			if(cpu != imported.source_to_map.at(original) || cpu != gpu)
				throw std::runtime_error("Date-line seam returned the wrong province on one side for " + simple_fs::native_to_utf8(name));
		}
		if(manifest.is_open()) manifest << simple_fs::native_to_utf8(name) << "\t0\t0\t0\t1444\t1445\t"
			<< cx << '\t' << cy << '\t' << std::asin(view.camera_pose().sine) * 57.2957795f << '\t' << view.terrain_amount() << "\t0\t0\n";
	}
	camera.pos = position;
	camera.zoom = zoom;
	view.perspective_view = perspective;
	view.raised_terrain = raised;
	view.outlines = outlines;
	view.show_rivers = rivers;
	view.selected = selection;
	view.country = country;
	view.clip_map_edges = clipping;
}

template<class Preview>
void verify_surface_probes(Preview& view, imported_eu4 const* imported, std::string_view heights,
		preview_terrain_classes const& classes) {
	const auto* geography = imported ? &imported->snapshot.geography : nullptr;
	view.prepare_surface_probes(heights, geography ? std::span<const uint8_t>(geography->river_indices) : std::span<const uint8_t>{}, classes);
	const auto& raster = view.state.map_state.map_data;
	const auto heightmap = preview_height_bitmap::decode(heights, raster.size_x, raster.size_y);
	const auto pixel = [&](int x, int y) {
		std::array<uint8_t, 4> rgba{};
		glReadPixels(x, view.dock() + view.height - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
		return rgba;
	};
	const auto verify = [&](preview_surface_probe probe, auto expected) {
		view.draw(nullptr, probe);
		unsigned tested = 0;
		for(int row = 1; row < 7; ++row) for(int column = 1; column < 10; ++column) {
			const int x = view.width * column / 10, y = view.height * row / 7;
			const auto uv = view.map_under_cursor(x, y);
			if(!uv) continue;
			const auto at = glm::vec2(*uv) * glm::vec2(raster.size_x, raster.size_y);
			const auto cell = glm::uvec2(at);
			// Exact texel comparisons use points away from roundoff at raster boundaries.
			const auto frac = glm::fract(at);
			if(frac.x < .03f || frac.x > .97f || frac.y < .03f || frac.y > .97f) continue;
			if(pixel(x, y) != expected(cell.x, cell.y)) throw std::runtime_error("GPU surface probe returned unexpected source bytes");
			++tested;
		}
		if(tested < 12) throw std::runtime_error("Too few usable GPU surface probe samples");
	};
	verify(preview_surface_probe::province, [&](unsigned x, unsigned y) {
		const auto id = raster.province_id_map[size_t(y) * raster.size_x + x];
		return std::array<uint8_t, 4>{uint8_t(id), uint8_t(id >> 8), 0, 255};
	});
	if(!geography) return;
	verify_preview_map_edges(view, *imported);
	const auto gray = [](uint8_t v) { return std::array<uint8_t, 4>{v, v, v, 255}; };
	if(!heightmap) throw std::runtime_error("Installed surface probe heightmap unavailable");
	verify(preview_surface_probe::terrain_raster, [&](unsigned x, unsigned y) {
		return gray(geography->terrain_indices[size_t(y) * raster.size_x + x]);
	});
	verify(preview_surface_probe::river_raster, [&](unsigned x, unsigned y) {
		return gray(geography->river_indices[size_t(y) * raster.size_x + x]);
	});
	verify(preview_surface_probe::heightmap, [&](unsigned x, unsigned y) { return gray(uint8_t(heightmap->at(x, y))); });

	const int center_x = view.width / 2, center_y = view.height / 2;
	const auto& atlantic = imported->snapshot.map.provinces.at(1580);
	const float prior_zoom = view.state.map_state.zoom;
	const auto prior_pos = view.state.map_state.pos;
	const bool prior_water = view.animate_water;
	view.animate_water = true;
	view.state.map_state.zoom = 12.f;
	view.pin_anchor({float(atlantic.centroid_x) / raster.size_x, float(atlantic.centroid_y) / raster.size_y}, {float(center_x), float(center_y)});
	const auto id = view.pick(center_x, center_y);
	if(!id || !imported->snapshot.map.provinces.at(imported->map_to_source.at(id)).sea)
		throw std::runtime_error("Water normal probe did not resolve open sea");
	const auto normal_at = [&](std::chrono::seconds timestamp) {
		view.set_visual_time(timestamp);
		view.draw(nullptr, preview_surface_probe::water_normal);
		std::array<uint8_t, 12 * 12 * 4> patch{};
		glReadPixels(center_x - 6, view.dock() + view.height - center_y - 6, 12, 12, GL_RGBA, GL_UNSIGNED_BYTE, patch.data());
		return patch;
	};
	if(normal_at(std::chrono::seconds(2)) == normal_at(std::chrono::seconds(6)))
		throw std::runtime_error("Water normal probe returned a stationary sampled field");
	if(view.use_water_refraction) {
		if(!view.refraction.tile) throw std::runtime_error("Installed underwater terrain texture is unavailable");
		const bool prior_light = view.light_terrain;
		if(view.refraction.source_shading) {
			view.light_terrain = true;
			view.draw(nullptr, preview_surface_probe::sea_opacity);
			if(pixel(center_x, center_y) != gray(255))
				throw std::runtime_error("The full-resolution sea height probe did not show opaque open water");
		}
		view.draw(nullptr, preview_surface_probe::water_refraction);
		const auto bed = pixel(center_x, center_y);
		const auto bed_passes = view.refraction.passes;
		if(!bed_passes || (bed[0] == 0 && bed[1] == 0 && bed[2] == 0) ||
				view.refraction.target_size != glm::ivec2((view.width + 1) / 2, (view.height + 1) / 2))
			throw std::runtime_error("Underwater refraction target produced no bed sample");
		view.set_visual_time(std::chrono::seconds(9));
		view.draw(nullptr, preview_surface_probe::water_refraction);
		if(view.refraction.passes != bed_passes || pixel(center_x, center_y) != bed)
			throw std::runtime_error("Stationary refraction target changed with wave time");
		view.draw();
		const auto refracted = pixel(center_x, center_y);
		view.use_water_refraction = false;
		view.draw();
		if(pixel(center_x, center_y) == refracted || view.pick(center_x, center_y) != id)
			throw std::runtime_error("Refraction fallback did not change the surface or changed province picking");
		view.use_water_refraction = true;
		view.pan(.02f, 0.f);
		view.draw(nullptr, preview_surface_probe::water_refraction);
		if(view.refraction.passes != bed_passes + 1)
			throw std::runtime_error("Refraction target did not rebuild after camera movement");
		view.light_terrain = prior_light;
	}
	view.set_visual_time({});
	view.animate_water = prior_water;
	view.state.map_state.pos = prior_pos;
	view.state.map_state.zoom = prior_zoom;
	view.draw();
}

template<class Preview>
void capture_surface_probe_set(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory) {
	std::filesystem::create_directories(directory);
	std::ofstream bindings(directory / "texture-bindings.tsv"), picking(directory / "province-picking.tsv");
	if(!bindings || !picking) throw std::runtime_error("Cannot open surface probe manifests");
	picking.imbue(std::locale::classic());
	picking << "screen_x\tscreen_y\tu\tv\tcpu_compact\tgpu_compact\toriginal_id\tagree\n";
	view.draw(&bindings);
	view.capture(directory / "scene.bmp");
	for(size_t i = 0; i < preview_surface_probe_names.size(); ++i) {
		const auto probe = preview_surface_probe(i + 1);
		view.draw(nullptr, probe);
		view.capture(directory / (std::wstring(preview_surface_probe_names[i]) + L".bmp"));
		if(probe != preview_surface_probe::province) continue;
		for(int row : {1, 2, 3, 4, 5}) for(int column : {1, 2, 3, 4, 5}) {
			const int x = view.width * column / 6, y = view.height * row / 6;
			const auto uv = view.map_under_cursor(x, y);
			if(!uv) continue;
			const auto cpu = view.pick(x, y);
			std::array<uint8_t, 4> pixel{};
			glReadPixels(x, view.dock() + view.height - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
			const unsigned gpu = unsigned(pixel[0]) + 256u * pixel[1];
			picking << x << '\t' << y << '\t' << uv->x << '\t' << uv->y << '\t' << cpu << '\t' << gpu
				<< '\t' << imported.map_to_source.at(cpu) << '\t' << (cpu == gpu) << '\n';
		}
	}
	std::ofstream scene(directory / "probe-camera.tsv");
	scene.imbue(std::locale::classic());
	auto const& camera = view.state.map_state;
	scene << "width\theight\tcenter_u\tcenter_v\tzoom\tperspective\tcoast_height\twave_seconds\trefraction_passes\n"
		<< view.width << '\t' << view.height << '\t' << camera.pos.x << '\t' << camera.pos.y << '\t' << camera.zoom
		<< '\t' << view.perspective_view << '\t' << view.relief.coast_height() << '\t' << view.wave_time << '\t'
		<< view.refraction.passes << '\n';
	if(!scene || !bindings || !picking || glGetError() != GL_NO_ERROR) throw std::runtime_error("Surface probe capture failed");
}

template<class Preview>
void capture_fitted_water_study(Preview& view, std::string const& name, std::filesystem::path const& directory,
		preview_frame_timer const& timer, std::ostream& report) {
	struct variant { char const* name; int operation; bool overhead_eye = false; };
	constexpr std::array cases{
		variant{"baseline", 0}, variant{"without-cubemap", 5}, variant{"without-wave-diffuse", 7},
		variant{"geographic-water-only", 4}, variant{"native-specular", 10}, variant{"legacy-specular", 16},
		variant{"native-fresnel", 11},
		variant{"native-lighting", 14}, variant{"projection-eye", 0, true},
		variant{"native-lighting-projection-eye", 14, true}, variant{"native-fog-projection-eye", 15, true},
		variant{"water-colormap-bed", preview_water_study_bed_tint}, variant{"legacy-static-normal", 18}, variant{"baseline-repeat", 0}
	};
	const auto pose = view.camera_pose();
	for(const auto& sample : cases) {
		if(sample.operation == preview_water_study_bed_tint && !view.refraction.source_shading) continue;
		view.water_study_operation = sample.operation;
		view.study_overhead_eye = sample.overhead_eye;
		const auto [cpu, gpu] = timer.measure(view);
		view.capture(directory / simple_fs::utf8_to_native(name + "-water-" + sample.name + ".bmp"));
		if(view.refraction.source_shading && view.surface_program &&
				(sample.operation == preview_water_study_bed_tint || (sample.operation == 0 && !sample.overhead_eye))) {
			view.draw(nullptr, preview_surface_probe::water_refraction);
			view.capture(directory / simple_fs::utf8_to_native(name + "-bed-" + sample.name + ".bmp"));
		}
		report << name << '\t' << sample.name << '\t' << pose.perspective << '\t'
			<< (pose.perspective ? pose.eye().z :
				(sample.overhead_eye ? pose.overhead_eye_height(view.state.map_state.zoom) : 0.f))
			<< '\t' << cpu << '\t' << gpu << '\n';
	}
	view.water_study_operation = 0;
	view.study_overhead_eye = false;
}

template<class Preview>
void capture_font_sampler_study(Preview& view, std::filesystem::path const& directory, std::string const& name,
		std::ostream& report, preview_frame_timer const& timer) {
	view.terrain = false;
	view.terrain_mix = 0.f;
	view.captions = false;
	view.draw();
	view.capture(directory / simple_fs::utf8_to_native(name + "-labels-off.bmp"));
	view.captions = true;
	const auto generation = view.labels.layout_generation();
	struct sample { std::string_view name; preview_font_sampler sampler; };
	constexpr std::array samples{
		sample{"nearest", {}},
		sample{"trilinear", {GL_LINEAR_MIPMAP_LINEAR, 0.f}},
		sample{"nearest-biased", {GL_LINEAR_MIPMAP_NEAREST, -1.f}},
		sample{"source", preview_stock_font_sampler}
	};
	for(const auto& sample : samples) {
		view.labels.configure_atlas(sample.sampler);
		const auto [submit, gpu] = timer.measure(view);
		view.capture(directory / simple_fs::utf8_to_native(name + "-labels-" + std::string(sample.name) + ".bmp"));
		report << name << '\t' << sample.name << '\t' << view.labels.atlas_last_mip() << '\t' << sample.sampler.lod_bias
			<< '\t' << view.labels.records().size() << '\t' << submit << '\t' << gpu << '\n';
	}
	if(view.labels.layout_generation() != generation) throw std::runtime_error("Font sampling rebuilt a fixed label layout");
}

template<class Preview>
void capture_reference_views(Preview& view, imported_eu4 const& imported,
		std::filesystem::path const& input, std::filesystem::path const& directory) {
	std::ifstream points(input);
	const auto& raster = view.state.map_state.map_data;
	const glm::vec2 size(float(raster.size_x), float(raster.size_y)), viewport(float(view.width), float(view.height));
	const auto views = read_preview_reference(points, size, viewport);
	std::ofstream cameras(directory / "reference-cameras.tsv"), residuals(directory / "reference-landmarks.tsv");
	std::ofstream labels(directory / "reference-labels.tsv");
	// Every glyph's centre and height, for comparing name curves letter by letter with the reference.
	std::ofstream letters(directory / "reference-glyphs.tsv");
	// Every candidate path a name can follow, in map texels, in the order the layout tries them.
	{
		std::ofstream paths(directory / "reference-label-paths.tsv");
		paths.imbue(std::locale::classic());
		paths << "country\tpath\tpoint\tx\ty\n";
		const auto& catalog = view.data.catalog;
		for(const auto& country : catalog.countries)
			for(auto i = country.first_path; i < country.last_path; ++i) {
				const auto& path = catalog.label_paths[i];
				for(uint32_t n = 0; n < path.point_count; ++n) {
					const auto point = catalog.label_points[path.first_point + n] * size;
					paths << country.tag << '\t' << i - country.first_path << '\t' << n << '\t' << point.x << '\t' << point.y << '\n';
				}
			}
	}
	letters.imbue(std::locale::classic());
	letters << "view\tcountry\tglyph\tx\ty\theight_px\n";
	labels.imbue(std::locale::classic());
	labels << "view\tcountry\towned_provinces\tlabel_px\tturn_degrees\tx\ty\twidth\theight\tink_span_px\theading_degrees\n";
	cameras.imbue(std::locale::classic());
	residuals.imbue(std::locale::classic());
	cameras << "view\tmap_mode\tscenario_date\twidth\theight\tprojection\tcenter_x\tcenter_y\tzoom\tpitch_degrees\teye_height\tlandmark_count\trms_px\tmax_px\tlabels\tcpu_submit_ms\tgpu_ms\tlabel_layout_ms\n";
	residuals << "view\tlandmark\tmap_x\tmap_y\treference_x\treference_y\tmercator_x\tmercator_y\terror_px\n";
	const bool study_borders = GetEnvironmentVariableW(L"MERCATOR_BORDER_STUDY", nullptr, 0) > 1;
	if(study_borders) {
		if(!view.surface_program) throw std::runtime_error("Border study requires surface probes");
		std::ofstream owners(directory / "border-provinces.tsv");
		if(!owners) throw std::runtime_error("Cannot open border province lookup");
		owners << "compact\toriginal\towner\tpainted\tsea\tlake\n";
		for(unsigned id = 1; id < imported.map_to_source.size(); ++id) {
			const auto original = imported.map_to_source[id];
			const auto& province = imported.snapshot.map.provinces.at(original);
			owners << id << '\t' << original << '\t' << view.data.catalog.owners.at(id)
				<< '\t' << bool(view.data.catalog.political_colors.at(id) >> 24) << '\t' << province.sea << '\t' << province.lake << '\n';
		}
	}
	const bool study_font = GetEnvironmentVariableW(L"MERCATOR_LABEL_SAMPLER_STUDY", nullptr, 0) > 1;
	std::ofstream font;
	if(study_font) {
		if(!view.labels.uses_installed_font()) throw std::runtime_error("Font sampling study needs the installed atlas");
		font.open(directory / "font-sampler.tsv");
		if(!font) throw std::runtime_error("Cannot create font sampling report");
		font.imbue(std::locale::classic());
		font << "view\tvariant\tlast_mip\tlod_bias\tlabels\tcpu_ms\tgpu_ms\n";
	}
	std::ofstream water;
	if(view.study_water) {
		water.open(directory / "fitted-water-study.tsv");
		if(!water) throw std::runtime_error("Cannot create fitted water study report");
		water.imbue(std::locale::classic());
		water << "view\tvariant\tperspective\toptical_eye_height\tcpu_ms\tgpu_ms\n";
	}
	view.markers = false;
	view.sites = true;
	const auto height = [&](float zoom, glm::dvec2 point) {
		const float weight = view.terrain_amount_at(zoom);
		return weight > 0.f ? weight * view.relief.at(float(point.x / size.x), float(point.y / size.y)) : 0.f;
	};
	const auto peak = [&](float zoom) { return view.terrain_amount_at(zoom) * view.relief.peak(); };
	const preview_frame_timer timer;
	for(auto const& reference : views) {
		const auto fit = fit_preview_reference(view.camera_settings, size, viewport, view.fit_zoom(), reference.landmarks, height, peak);
		view.perspective_view = fit.perspective;
		view.state.map_state.pos = fit.center;
		view.state.map_state.zoom = fit.zoom;
		const auto pose = view.camera_pose();
		double max_error = 0.;
		for(auto const& point : reference.landmarks) {
			const auto projected = project_preview_reference(pose, fit, point.map, height);
			const auto error = glm::distance(glm::dvec2(projected), point.pixel);
			max_error = std::max(max_error, error);
			residuals << reference.name << '\t' << point.name << '\t' << point.map.x << '\t' << point.map.y
				<< '\t' << point.pixel.x << '\t' << point.pixel.y << '\t' << projected.x << '\t' << projected.y << '\t' << error << '\n';
		}
		const auto rms = std::sqrt(fit.squared_error / double(reference.landmarks.size()));
		// MERCATOR_REFERENCE_MAP_MODE=<preview_map_mode index> draws the first frame in that map mode instead of political
		// (to compare a map mode with a native capture at the fitted camera).
		if(wchar_t value[8]{}; GetEnvironmentVariableW(L"MERCATOR_REFERENCE_MAP_MODE", value, 8) > 0) {
			const auto index = std::wcstoul(value, nullptr, 10);
			if(index < unsigned(preview_map_mode::count)) view.select_map_mode(preview_map_mode(index));
		}
		for(bool terrain : {false, true}) {
			const auto mode = terrain ? "terrain" : "political";
			view.terrain = terrain;
			view.terrain_mix = terrain ? 1.f : 0.f;
			view.captions = !terrain && view.captions_loaded; // names fade with camera distance themselves
			const auto [submit, gpu] = timer.measure(view);
			const auto name = reference.name + "-" + mode + ".bmp";
			view.capture(directory / simple_fs::utf8_to_native(name));
			cameras << reference.name << '\t' << mode << "\t1444-11-11\t" << view.width << '\t' << view.height
				<< '\t' << (fit.perspective ? "perspective" : "overhead") << '\t' << fit.center.x << '\t' << fit.center.y
				<< '\t' << fit.zoom << '\t' << std::asin(pose.sine) * 57.2957795f << '\t' << pose.eye().z << '\t' << reference.landmarks.size()
				<< '\t' << rms << '\t' << max_error << '\t' << view.labels.records().size() * size_t(view.captions) << '\t' << submit << '\t' << gpu
				<< '\t' << (view.captions ? view.labels.layout_ms() : 0.) << '\n';
			if(view.captions) for(const auto& record : view.labels.records()) {
				const auto& country = view.data.catalog.countries[record.country];
				const auto& rect = record.bounds;
				const auto ink = view.labels.glyph_ink().subspan(record.first, record.last - record.first);
				const auto travel = ink.back().at(.5f, .5f) - ink.front().at(.5f, .5f);
				const auto axis = glm::normalize(ink.size() > 1 && glm::length(travel) > 0.f ? travel : ink.front().along);
				float lo = std::numeric_limits<float>::max(), hi = std::numeric_limits<float>::lowest();
				for(const auto& letter : ink) for(float u : {0.f, 1.f}) for(float v : {0.f, 1.f}) {
					const auto position = glm::dot(letter.at(u, v), axis);
					lo = std::min(lo, position);
					hi = std::max(hi, position);
				}
				const float heading = std::atan2(axis.y, axis.x) * 57.2957795f;
				for(size_t n = 0; n < ink.size(); ++n) {
					const auto centre = ink[n].at(.5f, .5f);
					letters << reference.name << '\t' << country.tag << '\t' << n << '\t' << centre.x << '\t' << centre.y
						<< '\t' << glm::length(ink[n].down) << '\n';
				}
				labels << reference.name << '\t' << country.tag << '\t' << country.owned << '\t' << record.line_pixels
					<< '\t' << record.turn_degrees << '\t' << rect.left << '\t' << rect.top
					<< '\t' << rect.right - rect.left << '\t' << rect.bottom - rect.top << '\t' << hi - lo << '\t' << heading << '\n';
			}
		}
		if(study_font && fit.zoom < 8.f) capture_font_sampler_study(view, directory, reference.name, font, timer);
		if(study_borders) {
			view.terrain = false;
			view.terrain_mix = 0.f;
			view.captions = false;
			for(bool enabled : {false, true}) {
				view.outlines = enabled;
				view.draw();
				view.capture(directory / simple_fs::utf8_to_native(reference.name + (enabled ? "-borders-on.bmp" : "-borders-off.bmp")));
			}
		}
		if(view.surface_program || view.study_water) {
			view.terrain = false;
			view.terrain_mix = 0.f;
			view.captions = view.captions_loaded && fit.zoom < 8.f;
			if(view.surface_program)
				capture_surface_probe_set(view, imported, directory / (simple_fs::utf8_to_native(reference.name) + L"-probes"));
			if(view.study_water)
				capture_fitted_water_study(view, reference.name, directory, timer, water);
		}
	}
	if(study_borders) {
		view.captions = view.sites = false;
		verify_preview_map_edges(view, imported, directory);
	}
	if(!cameras || !residuals || !labels || (study_font && !font) || (view.study_water && !water) || glGetError() != GL_NO_ERROR)
		throw std::runtime_error("Reference capture failed");
}

enum class preview_water_study_mode { material, clock, reflection };

// Map coordinates used in the matching Black Sea studies.
constexpr std::array preview_water_study_sites{
	std::pair{L"crimea-shore", glm::vec2(3366.f, 641.f)},
	std::pair{L"black-sea", glm::vec2(3390.f, 674.f)}
};

template<class Preview>
void capture_water_study(Preview& view, std::filesystem::path const& directory, preview_water_study_mode mode,
		std::optional<preview_reference_camera> calibrated) {
	constexpr std::array names{
		L"baseline", L"without-wave-first", L"without-wave-second", L"without-static-normal",
		L"without-bed-colormap", L"without-cubemap", L"constant-fresnel", L"without-wave-diffuse",
		L"without-specular", L"legacy-palette-blend", L"narrow-specular", L"steeper-fresnel",
		L"without-waves", L"legacy-water"
	};
	struct variant {
		wchar_t const* name;
		int operation;
		float reflection_anisotropy = 1.f, noise_anisotropy = 1.f;
		bool seamless_edges = false;
	};
	constexpr std::array reflection_filters{
		variant{L"reflection-base-level", 19}, variant{L"reflection-finer-mip", 20}, variant{L"reflection-coarser-mip", 21}
	};
	const auto& map = view.state.map_state.map_data;
	const glm::vec2 size(float(map.size_x), float(map.size_y));
	view.state.map_state.zoom = preview_camera::closest_zoom;
	view.selected = 0;
	view.captions = view.sites = view.markers = false;
	view.show_rivers = view.outlines = false;
	view.terrain = false;
	view.terrain_mix = 0.f;
	view.clock.pause(true);
	if(!view.wave_noise || !view.wave_normal || !view.reflection || !view.relief.depth_texture())
		throw std::runtime_error("Water study requires the installed wave, reflection and depth assets");
	std::ofstream manifest(directory / "water-study.tsv");
	manifest.imbue(std::locale::classic());
	manifest << "view\toperation\tu\tv\tzoom\twidth\theight\twave_seconds\tclock_units_per_second\tgpu_ms\n";
	const preview_frame_timer timer;
	const auto site = [&](wchar_t const* name, glm::vec2 center) {
		if(calibrated) view.state.map_state.pos = center / size;
		else view.pin_anchor(center / size, {view.width * .5f, view.height * .5f});
		const auto pose = view.state.map_state.pos;
		const auto folder = directory / name;
		std::filesystem::create_directories(folder);
		const auto capture = [&](wchar_t const* operation) {
			const auto times = timer.measure(view);
			view.capture(folder / (std::wstring(operation) + L".bmp"));
			manifest << simple_fs::native_to_utf8(name) << '\t' << simple_fs::native_to_utf8(operation)
				<< '\t' << pose.x << '\t' << pose.y << '\t' << view.state.map_state.zoom << '\t' << view.width
				<< '\t' << view.height << '\t' << view.wave_time << '\t' << view.water_clock_rate << '\t' << times.second << '\n';
		};
		if(mode == preview_water_study_mode::clock) {
			constexpr std::array rates{
				std::pair{L"clock-legacy", preview_legacy_wave_clock_rate}, std::pair{L"clock-one-unit", 1.f},
				std::pair{L"clock-one-and-half-units", 1.5f}
			};
			const float live_rate = view.water_clock_rate;
			for(auto const& [label, rate] : rates) {
				view.water_clock_rate = rate;
				for(unsigned frame = 0; frame < 15; ++frame) {
					view.set_visual_time(std::chrono::milliseconds(800 + 234 * frame));
					auto file = std::wstring(label) + L"-" + std::to_wstring(100 + frame);
					capture(file.c_str());
				}
			}
			view.water_clock_rate = live_rate;
			return;
		}
		if(mode == preview_water_study_mode::reflection) {
			constexpr std::array comparisons{
				variant{L"baseline", 0}, variant{L"without-cubemap", 5},
				reflection_filters[0], reflection_filters[1], reflection_filters[2],
				variant{L"reflection-mirror-east", 22}, variant{L"reflection-mirror-north", 23},
				variant{L"source-fresnel", 11}, variant{L"source-lighting", 14},
				variant{L"reflection-seamless", 0, 1.f, 1.f, true},
				variant{L"reflection-anisotropy-four", 0, 4.f}, variant{L"noise-anisotropy-four", 0, 1.f, 4.f}
			};
			const bool anisotropic_filtering = GLEW_EXT_texture_filter_anisotropic || GLEW_ARB_texture_filter_anisotropic;
			GLfloat max_anisotropy = 1.f;
			if(anisotropic_filtering) glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &max_anisotropy);
			const auto set_anisotropy = [](GLenum unit, GLenum target, GLuint texture, GLfloat amount) {
				GLint prior_unit = 0;
				glGetIntegerv(GL_ACTIVE_TEXTURE, &prior_unit);
				glActiveTexture(unit);
				glBindTexture(target, texture);
				glTexParameterf(target, GL_TEXTURE_MAX_ANISOTROPY_EXT, amount);
				glActiveTexture(GLenum(prior_unit));
			};
			for(unsigned frame = 0; frame < 6; ++frame) {
				view.set_visual_time(std::chrono::milliseconds(800 + 234 * frame));
				const auto suffix = L"-" + std::to_wstring(100 + frame);
				for(auto const& sample : comparisons) {
					if(std::max(sample.reflection_anisotropy, sample.noise_anisotropy) > max_anisotropy) continue;
					view.water_study_operation = sample.operation;
					if(sample.reflection_anisotropy > 1.f)
						set_anisotropy(GL_TEXTURE14, GL_TEXTURE_CUBE_MAP, view.reflection, sample.reflection_anisotropy);
					if(sample.noise_anisotropy > 1.f)
						set_anisotropy(GL_TEXTURE12, GL_TEXTURE_2D, view.wave_noise, sample.noise_anisotropy);
					const auto name_with_phase = sample.name + suffix;
					if(sample.seamless_edges) glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
					capture(name_with_phase.c_str());
					if(sample.seamless_edges && !view.seamless_water_reflections) glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
					if(sample.reflection_anisotropy > 1.f) set_anisotropy(GL_TEXTURE14, GL_TEXTURE_CUBE_MAP, view.reflection, 1.f);
					if(sample.noise_anisotropy > 1.f) set_anisotropy(GL_TEXTURE12, GL_TEXTURE_2D, view.wave_noise, 1.f);
				}
				view.water_study_operation = 0;
				if(view.surface_program) {
					view.draw(nullptr, preview_surface_probe::water_reflection);
					view.capture(folder / (L"raw-reflection" + suffix + L".bmp"));
					view.draw(nullptr, preview_surface_probe::water_reflection_lod);
					view.capture(folder / (L"reflection-lod" + suffix + L".bmp"));
				}
			}
			return;
		}
		view.set_visual_time(std::chrono::milliseconds(800));
		for(size_t i = 0; i < names.size(); ++i) {
			view.water_study_operation = int(i);
			capture(names[i]);
		}
		for(auto const& sample : reflection_filters) {
			view.water_study_operation = sample.operation;
			capture(sample.name);
		}
		view.water_study_operation = 0;
		capture(L"baseline-repeat");
		for(unsigned frame = 0; frame < 15; ++frame) {
			view.set_visual_time(std::chrono::milliseconds(800 + 160 * frame));
			const auto number = std::to_wstring(frame + 100);
			view.water_study_operation = 0;
			capture((L"motion-" + number).c_str());
			view.water_study_operation = 13;
			capture((L"legacy-motion-" + number).c_str());
		}
		view.water_study_operation = 0;
	};
	if(calibrated) {
		const glm::vec2 viewport(float(view.width), float(view.height));
		view.reference_camera.emplace(size, viewport, calibrated->units_per_pixel, calibrated->perspective_per_pixel);
		view.perspective_view = true;
		site(L"registered", calibrated->center);
		view.reference_camera.reset();
	} else {
		for(const auto& [name, center] : preview_water_study_sites) site(name, center);
	}
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Water study capture failed");
}

template<class Preview>
void capture_restore_study(Preview& view, std::filesystem::path const& directory) {
	const auto& map = view.state.map_state.map_data;
	const glm::vec2 size(float(map.size_x), float(map.size_y));
	view.state.map_state.zoom = preview_camera::closest_zoom;
	view.captions = view.sites = view.markers = view.outlines = view.show_rivers = false;
	view.clock.pause(true);
	view.set_visual_time(std::chrono::milliseconds(800));
	std::ofstream manifest(directory / "restore.tsv");
	manifest.imbue(std::locale::classic());
	manifest << "view\tmode\twidth\theight\tcpu_ms\tgpu_ms\tdraw_calls\n";
	const preview_frame_timer timer;
	constexpr std::array modes{
		std::pair{L"ordinary", preview_restore_mode::off},
		std::pair{L"levels", preview_restore_mode::levels},
		std::pair{L"seasonal", preview_restore_mode::seasonal}
	};
	for(const auto& [site, center] : preview_water_study_sites) {
		view.pin_anchor(center / size, {view.width * .5f, view.height * .5f});
		for(const auto& [name, mode] : modes) {
			view.restore_mode = mode;
			const auto [cpu, gpu] = timer.measure(view);
			view.capture(directory / (std::wstring(site) + L"-" + name + L".bmp"));
			manifest << simple_fs::native_to_utf8(site) << '\t' << simple_fs::native_to_utf8(name)
				<< '\t' << view.width << '\t' << view.height << '\t' << cpu << '\t' << gpu << '\t' << view.draw_calls << '\n';
		}
	}
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Scene restore capture failed");
}

template<class Preview>
void capture_river_study(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory,
		std::chrono::steady_clock::duration import_time, std::chrono::steady_clock::duration init_time) {
	auto& material = view.boundaries.river_material;
	if(!material.ready()) throw std::runtime_error("River study needs MERCATOR_RIVER_MATERIAL=1 and four installed material textures");
	view.captions = view.markers = view.sites = view.outlines = view.show_models = false;
	view.terrain = view.animate_water = true;
	view.terrain_mix = 1.f;
	view.clock.pause(true);
	view.state.map_state.zoom = preview_camera::closest_zoom;
	std::ofstream manifest(directory / "river-study.tsv");
	manifest.imbue(std::locale::classic());
	manifest << "# import_ms=" << std::chrono::duration<double, std::milli>(import_time).count()
		<< "\tready_ms=" << std::chrono::duration<double, std::milli>(init_time).count() << '\n';
	manifest << "site\tmode\tzoom\twave_seconds\tcpu_ms\tgpu_ms\tdraw_calls\tpeak_working_set_bytes\n";
	const preview_frame_timer timer;
	auto const& map = imported.snapshot.map;
	constexpr std::array sites{std::pair{L"seine", 183u}, std::pair{L"rhine", 78u}};
	for(const auto& [site, province_id] : sites) {
		const auto city = imported.snapshot.geography.city(province_id);
		view.pin_anchor({city.x / map.width, city.image_y(map.height) / map.height}, {view.width * .5f, view.height * .5f});
		const auto capture = [&](wchar_t const* name) {
			const auto [cpu, gpu] = timer.measure(view);
			view.capture(directory / (std::wstring(site) + L"-" + name + L".bmp"));
			PROCESS_MEMORY_COUNTERS memory{};
			K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
			manifest << simple_fs::native_to_utf8(site) << '\t' << simple_fs::native_to_utf8(name)
				<< '\t' << view.state.map_state.zoom << '\t' << view.wave_time << '\t' << cpu << '\t' << gpu
				<< '\t' << view.draw_calls << '\t' << memory.PeakWorkingSetSize << '\n';
		};
		view.set_visual_time(std::chrono::milliseconds(800));
		view.show_rivers = false;
		capture(L"no-river");
		view.show_rivers = true;
		material.visible = false;
		capture(L"stroke");
		material.visible = true;
		capture(L"animated-100");
		capture(L"repeat");
		for(unsigned frame = 1; frame < 12; ++frame) {
			view.set_visual_time(std::chrono::milliseconds(800 + 120 * frame));
			const auto name = L"animated-" + std::to_wstring(100 + frame);
			capture(name.c_str());
		}
		view.set_visual_time(std::chrono::milliseconds(1280));
		view.show_rivers = false;
		capture(L"no-river-later");
	}
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("River material capture failed");
}


enum class contour_study { geometry, junctions, border_mips };

template<class Preview>
void capture_contour_study(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory, contour_study study) {
	struct location { wchar_t const* name; unsigned original_id; };
	const bool materials = study == contour_study::border_mips;
	constexpr std::array geography{location{L"tunis", 341}, location{L"genoa", 101}, location{L"venice", 112}};
	constexpr std::array ribbon_sites{location{L"marwar", 514}, location{L"genoa", 101}, location{L"venice", 112}};
	const auto& sites = materials ? ribbon_sites : geography;
	auto const* report = materials ? "border-mips.tsv" : study == contour_study::junctions ? "junction-study.tsv" : "contour-study.tsv";
	std::ofstream manifest(directory / report);
	manifest.imbue(std::locale::classic());
	manifest << "region\tpath\tpixels_per_texel\tbefore_cpu_ms\tafter_cpu_ms\tbefore_gpu_ms\tafter_gpu_ms"
		"\tchanged_color_pixels\tchanged_raster_ids\tpicking_samples\n";
	const preview_frame_timer timer;
	view.perspective_view = view.raised_terrain = false;
	view.animate_water = view.sites = view.markers = false;
	view.selected = 0;
	view.country = 0;
	view.clock.pause(true);
	const auto& map = imported.snapshot.map;
	auto& camera = view.state.map_state;
	using pixel = std::array<uint8_t, 4>;
	std::vector<pixel> before(size_t(view.width) * view.height), after(before.size()), ids(before.size()), revised_ids(before.size());
	const auto read = [&](auto& dest) {
		glReadPixels(0, view.dock(), view.width, view.height, GL_RGBA, GL_UNSIGNED_BYTE, dest.data());
	};
	struct framing { wchar_t const* name; float coverage; };
	constexpr std::array transitions{framing{L"medium", 3.f}, framing{L"close", 11.f}};
	constexpr std::array junction_views{framing{L"minimum", -1.f}, framing{L"overview", 1.f},
		framing{L"close", 11.f}, framing{L"maximum", 0.f}};
	const auto views = study == contour_study::geometry ? std::span<const framing>(transitions) : std::span<const framing>(junction_views);
	for(const auto& site : sites) for(const auto& [path, coverage] : views) {
		const bool minimum = coverage < 0.f;
		if(minimum && site.original_id != sites.front().original_id) continue;
		const auto region = minimum ? L"world" : site.name;
		const auto label = std::wstring(region) + L"-" + path;
		if(minimum) view.fit();
		else {
			auto const& area = map.provinces.at(site.original_id);
			camera.zoom = coverage == 0.f ? preview_camera::closest_zoom :
				std::min(preview_camera::closest_zoom, coverage * map.height / view.height);
			camera.pos = {float(area.centroid_x) / map.width, float(area.centroid_y) / map.height};
		}
		const auto pose = view.camera_pose();
		auto& enabled = materials ? view.border_mip_filtering : study == contour_study::junctions ?
			view.refine_border_junctions : view.smooth_contours;
		enabled = false;
		const auto [before_cpu, before_gpu] = timer.measure(view);
		view.capture(directory / (label + L"-before.bmp"));
		read(before);
		view.draw(nullptr, preview_surface_probe::province);
		read(ids);
		enabled = true;
		const auto [after_cpu, after_gpu] = timer.measure(view);
		view.capture(directory / (label + L"-after.bmp"));
		read(after);
		view.draw(nullptr, preview_surface_probe::province);
		read(revised_ids);
		unsigned changed = 0, changed_ids = 0, checks = 0;
		for(size_t i = 0; i < before.size(); ++i) {
			changed += before[i] != after[i];
			changed_ids += ids[i] != revised_ids[i];
		}
		for(int y = 30; y < view.height; y += 67) for(int x = 30; x < view.width; x += 67) {
			const auto& gpu = ids[size_t(view.height - 1 - y) * view.width + x];
			// The province probe reserves nonzero blue for the clear color beyond the map.
			const auto expected = gpu[2] == 0 ? uint16_t(gpu[0] | (unsigned(gpu[1]) << 8u)) : uint16_t(0);
			if(view.pick(x, y, pose) != expected)
				throw std::runtime_error("Smoothing fixture CPU and GPU province picking disagreed in " +
					simple_fs::native_to_utf8(label) + " at " + std::to_string(x) + "," + std::to_string(y));
			++checks;
		}
		const bool expect_change = study == contour_study::geometry || coverage == 0.f || coverage > 4.f;
		if((changed != 0) != expect_change || changed_ids)
			throw std::runtime_error("Smoothing fixture changed unexpected pixels or raw province IDs");
		manifest << simple_fs::native_to_utf8(region) << '\t' << simple_fs::native_to_utf8(path) << '\t'
			<< pose.pixels_per_texel << '\t' << before_cpu << '\t' << after_cpu << '\t' << before_gpu << '\t' << after_gpu
			<< '\t' << changed << '\t' << changed_ids << '\t' << checks << '\n';
	}
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Contour capture failed");
}


template<class Preview>
void capture_coast_layers(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory) {
	struct place { wchar_t const* name; unsigned province_id; };
	constexpr std::array sites{place{L"gibraltar", 226}, place{L"venice", 112}, place{L"tunis", 341}};
	struct layer { wchar_t const* name; bool fragment, vector, water, river, aligned = false; };
	constexpr std::array layers{
		layer{L"no-shore-strokes", false, false, true, false},
		layer{L"complete", true, true, true, false},
		layer{L"fragment-only", true, false, true, false},
		layer{L"vector-only", false, true, true, false},
		layer{L"flat-water", false, false, false, false},
		layer{L"with-rivers", true, true, true, true},
		layer{L"aligned", true, true, true, false, true},
		layer{L"aligned-single-path", true, false, true, false, true},
	};
	std::ofstream manifest(directory / "coast-layers.tsv");
	if(!manifest) throw std::runtime_error("Cannot open coast-layer capture manifest");
	manifest.imbue(std::locale::classic());
	manifest << "# first_water=" << province::to_map_id(view.state.province_definitions.first_sea_province) << '\n'
		<< "view\tlayer\tpixels_per_texel\tpixels_changed_from_no_shore_strokes\tcpu_ms\tgpu_ms\tdraw_calls\n";
	view.perspective_view = view.raised_terrain = false;
	view.sites = view.markers = view.captions = view.show_vegetation = false;
	view.selected = 0;
	view.country = 0;
	view.clock.pause(true);
	view.set_visual_time(std::chrono::seconds(2));
	const auto& map = imported.snapshot.map;
	auto& camera = view.state.map_state;
	const preview_frame_timer timer;
	using pixel = std::array<uint8_t, 4>;
	std::vector<pixel> reference(size_t(view.width) * view.height), frame(reference.size());
	std::vector<pixel> original(reference.size()), aligned(reference.size());
	for(const auto& site : sites) for(const bool maximum : {false, true}) {
		const auto name = std::wstring(site.name) + (maximum ? L"-maximum" : L"-transition");
		const auto& area = map.provinces.at(site.province_id);
		camera.zoom = maximum ? preview_camera::closest_zoom : 6.f * map.height / view.height;
		camera.pos = {float(area.centroid_x) / map.width, float(area.centroid_y) / map.height};
		view.draw(nullptr, preview_surface_probe::province);
		view.capture(directory / (name + L"-province.bmp"));
		for(const auto& choice : layers) {
			view.align_shore_strokes = choice.aligned;
			view.fragment_shore_strokes = choice.fragment;
			view.vector_shore_strokes = choice.vector;
			view.animate_water = choice.water;
			view.show_rivers = choice.river;
			const auto [cpu, gpu] = timer.measure(view);
			view.capture(directory / (name + L"-" + choice.name + L".bmp"));
			glReadPixels(0, view.dock(), view.width, view.height, GL_RGBA, GL_UNSIGNED_BYTE, frame.data());
			const std::wstring_view mode(choice.name);
			if(mode == layers.front().name) reference = frame;
			if(mode == L"complete") original = frame;
			if(mode == L"aligned") {
				if((original == frame) != maximum)
					throw std::runtime_error("Shoreline alignment affected the wrong zoom range");
				aligned = frame;
			}
			if(mode == L"aligned-single-path" && aligned != frame)
				throw std::runtime_error("Aligned shoreline still depends on a second stroke pass");
			unsigned changed = 0;
			for(size_t i = 0; i < frame.size(); ++i) changed += frame[i] != reference[i];
			if((mode == L"vector-only" && (maximum == (changed != 0))) ||
					((mode == L"complete" || mode == L"fragment-only" || mode == L"flat-water") && !changed))
				throw std::runtime_error("Unexpected coastline layer contribution in " + simple_fs::native_to_utf8(name) +
					" / " + simple_fs::native_to_utf8(mode));
			manifest << simple_fs::native_to_utf8(name) << '\t' << simple_fs::native_to_utf8(mode)
				<< '\t' << view.camera_pose().pixels_per_texel << '\t' << changed << '\t' << cpu << '\t' << gpu << '\t' << view.draw_calls << '\n';
		}
	}
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Coast-layer study failed");
}

template<class Preview>
void capture_map_parity(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory,
		std::chrono::steady_clock::duration import_time, std::chrono::steady_clock::duration init_time) {
	parity_framebuffer target_buffer;
	if(const auto size = parity_capture_size()) target_buffer.resize(view, *size);
	std::filesystem::create_directories(directory);
	if(GetEnvironmentVariableW(L"MERCATOR_MAP_EDGE_STUDY", nullptr, 0) > 1) {
		view.captions = view.sites = view.markers = view.show_models = false;
		verify_preview_map_edges(view, imported, directory);
		if(glGetError() != GL_NO_ERROR) throw std::runtime_error("Map edge study OpenGL error");
		return;
	}
	if(GetEnvironmentVariableW(L"MERCATOR_COAST_LAYER_STUDY", nullptr, 0) > 1) {
		capture_coast_layers(view, imported, directory);
		return;
	}
	const bool materials = GetEnvironmentVariableW(L"MERCATOR_BORDER_MIPS_STUDY", nullptr, 0) > 1;
	const bool junctions = GetEnvironmentVariableW(L"MERCATOR_JUNCTION_STUDY", nullptr, 0) > 1;
	if(materials || junctions || GetEnvironmentVariableW(L"MERCATOR_CONTOUR_STUDY", nullptr, 0) > 1) {
		capture_contour_study(view, imported, directory, materials ? contour_study::border_mips :
			junctions ? contour_study::junctions : contour_study::geometry);
		return;
	}
	if(GetEnvironmentVariableW(L"MERCATOR_RIVER_STUDY", nullptr, 0) > 1) {
		capture_river_study(view, imported, directory, import_time, init_time);
		return;
	}
	if(GetEnvironmentVariableW(L"MERCATOR_COAST_STUDY", nullptr, 0) > 1) {
		// Fyn (province 14) in the political mode at a range of zooms, for comparison with EU4's coastline outline.
		// MERCATOR_COAST_STUDY=2 keeps names on (country and province) for a presentation frame.
		const bool names = GetEnvironmentVariableW(L"MERCATOR_COAST_STUDY", nullptr, 0) > 1 && [] {
			wchar_t mode[4]{};
			return GetEnvironmentVariableW(L"MERCATOR_COAST_STUDY", mode, 4) > 0 && mode[0] == L'2';
		}();
		view.captions = names;
		view.markers = view.sites = view.show_models = false;
		// MERCATOR_COAST_MODELS=1 keeps the city, port, fort and sprawl models on, for comparing cities.
		if(GetEnvironmentVariableW(L"MERCATOR_COAST_MODELS", nullptr, 0) > 1) view.sites = view.show_models = true;
		view.select_map_mode(preview_map_mode::political);
		view.clock.pause(true);
		auto const& map = imported.snapshot.map;
		// MERCATOR_COAST_PROVINCE centres the study on another province (EU4 id), e.g. 153 for Pest.
		unsigned centre = 14;
		{
			wchar_t value[16]{};
			if(GetEnvironmentVariableW(L"MERCATOR_COAST_PROVINCE", value, 16) > 0) centre = unsigned(std::wcstoul(value, nullptr, 10));
		}
		const auto city = imported.snapshot.geography.city(centre);
		std::ofstream manifest(directory / "coast-study.tsv");
		manifest.imbue(std::locale::classic());
		manifest << "zoom\tpixels_per_texel\n";
		const preview_frame_timer timer;
		// MERCATOR_COAST_ZOOMS replaces the zoom list (comma-separated), e.g. "2,4,6" for distant views.
		std::vector<float> zooms{8.f, 12.f, 16.f, 22.f, 28.f, 33.f};
		{
			wchar_t value[128]{};
			if(GetEnvironmentVariableW(L"MERCATOR_COAST_ZOOMS", value, 128) > 0) {
				zooms.clear();
				for(wchar_t* at = value; *at;) {
					wchar_t* parsed = nullptr;
					const float zoom = std::wcstof(at, &parsed);
					if(parsed == at) break;
					if(zoom > 0.f) zooms.push_back(zoom);
					at = *parsed == L',' ? parsed + 1 : parsed;
				}
			}
		}
		for(const float zoom : zooms) {
			view.state.map_state.zoom = zoom;
			view.pin_anchor({city.x / map.width, city.image_y(map.height) / map.height}, {view.width * .5f, view.height * .5f});
			// MERCATOR_COAST_TIME_MS sets the animation clock (flags, water) for the frames.
			long time_ms = 800;
			if(wchar_t value[16]{}; GetEnvironmentVariableW(L"MERCATOR_COAST_TIME_MS", value, 16) > 0) time_ms = std::wcstol(value, nullptr, 10);
			view.set_visual_time(std::chrono::milliseconds(time_ms));
			timer.measure(view);
			view.capture(directory / (L"coast-" + std::to_wstring(int(zoom)) + L".bmp"));
			manifest << zoom << '\t' << view.camera_pose().pixels_per_texel << '\n';
		}
		return;
	}
	if(GetEnvironmentVariableW(L"MERCATOR_RESTORE_STUDY", nullptr, 0) > 1) {
		capture_restore_study(view, directory);
		return;
	}
	wchar_t* input = nullptr;
	size_t path_size = 0;
	if(_wdupenv_s(&input, &path_size, L"MERCATOR_REFERENCE_POINTS") == 0 && input) {
		const std::unique_ptr<wchar_t, decltype(&std::free)> path(input, std::free);
		if(*path.get()) {
			capture_reference_views(view, imported, path.get(), directory);
			return;
		}
	}
	if(view.study_water) {
		wchar_t* configured = nullptr;
		size_t length = 0;
		std::optional<preview_reference_camera> camera;
		if(_wdupenv_s(&configured, &length, L"MERCATOR_WAVE_REFERENCE_CAMERA") == 0 && configured) {
			const std::unique_ptr<wchar_t, decltype(&std::free)> path(configured, std::free);
			std::ifstream values{std::filesystem::path(path.get())};
			const auto& map = view.state.map_state.map_data;
			camera = read_preview_camera(values, {float(map.size_x), float(map.size_y)}, {float(view.width), float(view.height)});
		}
		auto mode = preview_water_study_mode::material;
		if(GetEnvironmentVariableW(L"MERCATOR_WAVE_CLOCK_STUDY", nullptr, 0) > 1) mode = preview_water_study_mode::clock;
		if(GetEnvironmentVariableW(L"MERCATOR_WATER_REFLECTION_STUDY", nullptr, 0) > 1) mode = preview_water_study_mode::reflection;
		capture_water_study(view, directory, mode, camera);
		return;
	}
	if(view.surface_program) {
		view.state.map_state.pos = {1670.f / 5632.f, 870.f / 2048.f};
		view.state.map_state.zoom = 11.f;
		view.captions = view.sites = false;
		capture_surface_probe_set(view, imported, directory);
		if(GetEnvironmentVariableW(L"MERCATOR_REFRACTION_BENCH", nullptr, 0)) benchmark_refraction_motion(view, directory);
		return;
	}
	std::ofstream manifest(directory / "captures.tsv");
	std::ofstream labels_manifest(directory / "labels.tsv");
	if(!manifest || !labels_manifest) throw std::runtime_error("Cannot open a map parity capture manifest");
	manifest.imbue(std::locale::classic());
	labels_manifest.imbue(std::locale::classic());
	labels_manifest << "camera\tcountry\tlabel_px\tturn_degrees\tglyphs\tx\ty\twidth\theight\n";
	manifest << "# scenario=1444-11-11\timport_ms=" << std::chrono::duration<double, std::milli>(import_time).count()
		<< "\tready_ms=" << std::chrono::duration<double, std::milli>(init_time).count()
		<< "\trenderer=" << glGetString(GL_RENDERER) << "\tcamera=" << (view.perspective_view ? "perspective" : "overhead") << "\n"
		<< "# sun_east=" << view.lighting.sun.x << "\tsun_up=" << view.lighting.sun.y << "\tsun_north=" << view.lighting.sun.z
		<< "\tcolor_attachment=" << preview_color_attachment() << "\tframebuffer_srgb=" << unsigned(glIsEnabled(GL_FRAMEBUFFER_SRGB)) << "\n"
		<< "name\tmode\tprovince_anchor\tu\tv\tzoom\twidth\theight\tlabels\tsites\tcpu_submit_ms\tgpu_ms\tdraw_calls\tview_pitch_deg\teye_height_map_texels\tlabel_count\tlabel_layout_ms\n";
	struct target { wchar_t const* name; unsigned id; float zoom; glm::vec2 center{}; };
	const std::array cases{
		target{L"europe-max", 165, 45.f}, target{L"europe-mid", 165, 4.f},
		target{L"europe-low", 165, 2.15f}, target{L"alps", 1871, 28.f},
		target{L"northern-italy", 104, 15.f}, target{L"british-isles", 236, 6.f},
		target{L"scandinavia", 1, 5.8f}, target{L"iberia", 219, 6.f},
		target{L"north-africa", 343, 4.7f}, target{L"middle-east", 382, 4.7f},
		target{L"central-asia", 454, 4.2f}, target{L"india", 522, 4.3f},
		target{L"china", 1816, 4.8f}, target{L"japan", 1020, 7.2f},
		target{L"north-america", 0, 2.6f, {.25f, .34f}}, target{L"south-america", 808, 2.8f},
		target{L"pacific", 0, 1.55f, {.98f, .54f}}, target{L"wrap-seam", 0, 9.f, {.002f, .47f}},
		target{L"lombardy-close", 0, 45.f, {2940.94f / 5632.f, 629.41f / 2048.f}}};
	const auto& sdk = imported.snapshot;
	preview_frame_timer timer;
	view.markers = false;
	view.sites = true;
	const auto times = [&] { return timer.measure(view); };
	for(auto const& entry : cases) {
		glm::vec2 anchor = entry.center;
		if(entry.id) {
			auto const& area = sdk.map.provinces.at(entry.id);
			if(!area.pixel_count) throw std::runtime_error("Parity capture anchor is missing from the installed map");
			anchor = {float(area.centroid_x) / sdk.map.width, float(area.centroid_y) / sdk.map.height};
		}
		view.state.map_state.pos = anchor;
		view.state.map_state.zoom = entry.zoom;
		const auto pose = view.camera_pose();
		for(bool terrain : {false, true}) {
			view.terrain = terrain;
			view.terrain_mix = terrain ? 1.f : 0.f;
			view.captions = !terrain && view.captions_loaded; // names fade with camera distance themselves
			const auto [submit, gpu] = times();
			const auto mode = terrain ? L"terrain" : L"political";
			view.capture(directory / (std::wstring(entry.name) + L"-" + mode + L".bmp"));
			manifest << simple_fs::native_to_utf8(entry.name) << '\t' << simple_fs::native_to_utf8(mode) << '\t'
				<< entry.id << '\t' << anchor.x << '\t' << anchor.y << '\t' << entry.zoom << '\t'
				<< view.width << '\t' << view.height << '\t' << view.captions << "\t1\t" << submit << '\t' << gpu
				<< '\t' << view.draw_calls << '\t' << std::asin(pose.sine) * 57.2957795f << '\t' << pose.eye().z
				<< '\t' << (view.captions ? view.labels.records().size() : 0) << '\t' << (view.captions ? view.labels.layout_ms() : 0.) << '\n';
			if(view.captions) for(const auto& record : view.labels.records()) {
				const auto& rect = record.bounds;
				labels_manifest << simple_fs::native_to_utf8(entry.name) << '\t' << view.data.catalog.countries[record.country].tag
					<< '\t' << record.line_pixels << '\t' << record.turn_degrees << '\t' << record.last - record.first
					<< '\t' << rect.left << '\t' << rect.top << '\t' << rect.right - rect.left << '\t' << rect.bottom - rect.top << '\n';
			}
		}
	}
	const auto& alps = sdk.map.provinces.at(1871);
	view.state.map_state.pos = {float(alps.centroid_x) / sdk.map.width, float(alps.centroid_y) / sdk.map.height};
	view.state.map_state.zoom = 28.f;
	view.terrain = true;
	view.terrain_mix = 1.f;
	view.captions = false;
	for(auto [sites, vegetation] : {std::pair{true, true}, std::pair{true, false}, std::pair{false, false}}) {
		view.sites = sites;
		view.show_vegetation = vegetation;
		const auto [submit, gpu] = times();
		manifest << "# alps_scene\tsites=" << sites << "\tvegetation=" << vegetation
			<< "\tcpu_submit_ms=" << submit << "\tgpu_ms=" << gpu << "\tdraw_calls=" << view.draw_calls << '\n';
	}
	if(GetEnvironmentVariableW(L"MERCATOR_VEGETATION_CAPTURE", nullptr, 0)) {
		std::ofstream trees(directory / "vegetation.tsv");
		if(!trees) throw std::runtime_error("Cannot open vegetation capture manifest");
		trees.imbue(std::locale::classic());
		trees << "region\tmode\tzoom\tdate\tquality\tcandidates\tinstances\ttriangles\tlod0\tlod1\tlod2\tlod3\tlod4\tcpu_submit_ms\tgpu_ms\n";
		const auto record = [&](std::wstring_view name, std::string_view mode, std::string_view date, std::string_view quality) {
			const auto [submit, gpu] = times();
			const auto& stats = view.models.foliage_stats();
			trees << simple_fs::native_to_utf8(name) << '\t' << mode << '\t' << view.state.map_state.zoom << '\t' << date << '\t'
				<< quality << '\t' << stats.candidates << '\t' << stats.instances << '\t' << stats.triangles;
			for(const auto count : stats.lod) trees << '\t' << count;
			trees << '\t' << submit << '\t' << gpu << '\n';
		};
		view.sites = false;
		view.show_vegetation = true;
		for(const auto& region : preview_foliage_targets) {
			view.state.map_state.pos = region.center;
			view.state.map_state.zoom = 16.f;
			view.finest_foliage = false;
			record(region.name, "terrain", "1444-11-11", "adaptive");
			view.capture(directory / (std::wstring(region.name) + L"-trees.bmp"));
			view.finest_foliage = true;
			record(region.name, "terrain", "1444-11-11", "finest");
		}
		view.finest_foliage = false;
		view.state.map_state.pos = {.72f, .16f};
		view.state.map_state.zoom = 6.f;
		view.terrain = false;
		view.terrain_mix = 0.f;
		record(L"siberia", "political", "1444-11-11", "adaptive");
		view.capture(directory / "siberia-political-trees.bmp");
		view.show_vegetation = false;
		record(L"siberia", "political", "1444-11-11", "hidden");
		view.capture(directory / "siberia-political-hidden.bmp");
		const auto original_date = view.state.current_date;
		view.state.map_state.pos = {.553f, .16f};
		view.state.map_state.zoom = 28.f;
		view.terrain = true;
		view.terrain_mix = 1.f;
		view.show_vegetation = true;
		view.state.current_date = sys::date({1445, 7, 15}, view.state.start_date);
		record(L"scandinavia", "terrain", "1445-07-15", "adaptive");
		view.capture(directory / "scandinavia-july.bmp");
		view.state.current_date = sys::date({1445, 10, 31}, view.state.start_date);
		record(L"scandinavia", "terrain", "1445-10-31", "adaptive");
		view.capture(directory / "scandinavia-october.bmp");
		view.state.current_date = original_date;
		if(!trees) throw std::runtime_error("Cannot write vegetation capture metrics");
	}
	if(GetEnvironmentVariableW(L"MERCATOR_SEASON_CAPTURE", nullptr, 0)) {
		std::ofstream seasons(directory / "seasons.tsv");
		if(!seasons) throw std::runtime_error("Cannot open seasonal capture manifest");
		seasons.imbue(std::locale::classic());
		seasons << "name\tdate\tfirst_palette\tsecond_palette\tmix\twinter_envelope\tsnow_enabled\tlight_enabled\tcpu_submit_ms\tgpu_ms\n";
		constexpr std::array<std::string_view, 4> names{"winter", "spring", "summer", "autumn"};
		const auto original_date = view.state.current_date;
		view.captions = view.sites = false;
		view.show_vegetation = view.light_terrain = true;
		view.terrain = true;
		view.terrain_mix = 1.f;
		view.state.map_state.zoom = 16.f;
		const auto record = [&](wchar_t const* name, sys::year_month_day date, bool snow = true, bool light = true) {
			view.state.current_date = sys::date(date, view.state.start_date);
			view.show_snow = snow;
			view.show_season_light = light;
			const auto sample = view.data.catalog.seasons.sample(date);
			const auto [submit, gpu] = times();
			view.capture(directory / (std::wstring(name) + L".bmp"));
			seasons << simple_fs::native_to_utf8(name) << '\t' << date.year << '-' << date.month << '-' << date.day << '\t'
				<< names[unsigned(sample.first)] << '\t' << names[unsigned(sample.second)] << '\t' << sample.mix << '\t'
				<< sample.snow << '\t' << snow << '\t' << light << '\t' << submit << '\t' << gpu << '\n';
		};
		view.state.map_state.pos = {.72f, .16f};
		record(L"agan-january", {1445, 1, 15});
		record(L"agan-january-no-snow", {1445, 1, 15}, false);
		record(L"agan-january-neutral-light", {1445, 1, 15}, true, false);
		record(L"agan-april", {1445, 4, 15});
		record(L"agan-july", {1445, 7, 15});
		record(L"agan-october", {1445, 10, 20});
		view.state.map_state.pos = {.534f, .675f};
		record(L"inner-kongo-january", {1445, 1, 15});
		record(L"inner-kongo-january-no-snow", {1445, 1, 15}, false);
		record(L"inner-kongo-july", {1445, 7, 15});
		view.state.current_date = original_date;
		view.show_snow = view.show_season_light = true;
		if(!seasons) throw std::runtime_error("Cannot write seasonal capture manifest");
	}
	if(GetEnvironmentVariableW(L"MERCATOR_GROUND_CAPTURE", nullptr, 0)) {
		std::ofstream objects(directory / "ground-objects.tsv");
		objects.imbue(std::locale::classic());
		objects << "region\tprovince\tvisible\tsubmitted\tdraw_calls\tcpu_submit_ms\tgpu_ms\n";
		view.captions = false;
		view.sites = true;
		view.terrain = view.light_terrain = view.show_vegetation = true;
		view.terrain_mix = 1.f;
		view.state.map_state.zoom = 45.f;
		for(auto const& [name, province] : {std::pair{L"cairo", 361u}, std::pair{L"kalahari", 1801u}}) {
			const auto ground = std::ranges::find_if(view.data.catalog.ground_objects,
				[&](auto const& object) { return object.original_id == province; });
			if(ground == view.data.catalog.ground_objects.end()) throw std::runtime_error("Missing ground-object capture anchor");
			view.pin_anchor(ground->position, {view.width * .5f, view.height * .5f});
			for(bool enabled : {false, true}) {
				view.show_ground_objects = enabled;
				const auto [submit, gpu] = times();
				view.capture(directory / (std::wstring(name) + (enabled ? L"-ground-on.bmp" : L"-ground-off.bmp")));
				objects << simple_fs::native_to_utf8(name) << '\t' << province << '\t' << enabled << '\t'
					<< view.models.ground_object_count() << '\t' << view.draw_calls << '\t' << submit << '\t' << gpu << '\n';
			}
		}
		if(!objects) throw std::runtime_error("Cannot write ground-object capture metrics");
	}
	if(GetEnvironmentVariableW(L"MERCATOR_STATIC_CAPTURE", nullptr, 0))
		capture_static_map_modes(view, directory, timer);
	if(GetEnvironmentVariableW(L"MERCATOR_VISIBILITY_CAPTURE", nullptr, 0)) {
		std::ofstream fog(directory / "visibility.tsv");
		fog.imbue(std::locale::classic());
		fog << "frame\tobserver\ttransition_ms\tweight\twidth\theight\tcpu_submit_ms\tgpu_ms\n";
		view.perspective_view = view.raised_terrain = view.captions = view.light_terrain = true;
		view.select_map_mode(preview_map_mode::political);
		view.terrain_mix = 0.f;
		view.state.map_state.pos = {.521f, .205f};
		view.state.map_state.zoom = 4.6f;
		const auto capture = [&](std::wstring const& file, unsigned observer, int elapsed) {
			const auto [submit, gpu] = times();
			view.capture(directory / (file + L".bmp"));
			fog << simple_fs::native_to_utf8(file) << '\t' << observer << '\t' << elapsed << '\t'
				<< view.visibility.weight() << '\t' << view.width << '\t' << view.height << '\t' << submit << '\t' << gpu << '\n';
		};
		view.set_visual_time(std::chrono::seconds(3));
		capture(L"visibility-clear", 0, 0);
		std::vector<preview_visibility> initial(imported.map_to_source.size()), revealed(initial.size());
		for(size_t index = 1; index < initial.size(); ++index) {
			const auto x = double(sdk.map.provinces.at(imported.map_to_source[index]).centroid_x) / sdk.map.width;
			if(x >= .528) initial[index] = preview_visibility::unexplored;
			else if(x >= .511) initial[index] = preview_visibility::unobserved;
			if(x >= .552) revealed[index] = preview_visibility::unexplored;
			else if(x >= .527) revealed[index] = preview_visibility::unobserved;
		}
		view.set_visibility(1, initial);
		capture(L"visibility-observer-a", 1, 0);
		view.set_visibility(1, revealed, std::chrono::milliseconds(400));
		for(int frame = 0; frame <= 5; ++frame) {
			const auto elapsed = frame * 80;
			view.set_visual_time(std::chrono::milliseconds(3000 + elapsed));
			capture(L"visibility-transition-" + std::to_wstring(frame), 1, elapsed);
			view.advance_visuals(std::chrono::milliseconds(80));
		}
		view.set_visibility(2, initial, std::chrono::milliseconds(400));
		view.set_visual_time(std::chrono::seconds(3));
		capture(L"visibility-observer-b", 2, 0);
		view.set_visibility(0, {});
		if(!fog) throw std::runtime_error("Cannot write visibility capture metrics");
	}
	PROCESS_MEMORY_COUNTERS memory{};
	K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
	manifest << "# peak_working_set_bytes=" << memory.PeakWorkingSetSize << '\n';
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Parity capture or GPU measurement failed");
}
#endif
}
}
