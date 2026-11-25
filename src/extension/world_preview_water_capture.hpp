#pragma once

namespace extension {
namespace {
class preview_water_capture {
	using real_clock = std::chrono::steady_clock;
	struct camera {
		wchar_t const* name;
		uint16_t province;
		float zoom;
		int row_offset = 0;
	};
	static constexpr std::array cameras{
		camera{L"pacific-mid", 1675, 6.f}, camera{L"pacific-max", 1675, preview_camera::closest_zoom},
		camera{L"atlantic", 1567, 12.f}, camera{L"mediterranean", 1300, 8.f},
		camera{L"lake-superior", 1663, 22.f, -9}
	};
	static constexpr unsigned sample_count = 15;
	static constexpr auto period = std::chrono::milliseconds(160);

	std::filesystem::path directory;
	std::ofstream manifest;
	size_t camera_index = 0;
	unsigned sample = 0;
	size_t multi_step_pixels = 0;
	float prior_wave_time = 0.f, reflection_mip_limit = 0.f;
	int half_width = 0, half_height = 0;
	glm::vec2 position{};
	real_clock::time_point start{}, deadline{};
	std::vector<uint8_t> previous, pixels;

public:
	explicit preview_water_capture(std::filesystem::path output) : directory(std::move(output)) {
		std::filesystem::create_directories(directory);
		manifest.open(directory / "water.tsv");
		if(!manifest) throw std::runtime_error("Cannot open water capture manifest");
		manifest.imbue(std::locale::classic());
		manifest << "view\tframe\toriginal_province\tu\tv\tzoom\tviewport_width\tviewport_height\troi_width\troi_height\telapsed_ms"
			"\twave_seconds\tclock_units_per_second\treflection_max_lod\tchanged_pixels\tchanged_2plus\tmean_abs_rgb\tmax_abs_rgb\tcpu_draw_ms\tswap_ms\n";
	}

	template<class Preview>
	void prepare(Preview& view, imported_eu4 const& imported) {
		const auto& camera = cameras.at(camera_index);
		const auto& map = imported.snapshot.map;
		const auto& province = map.provinces.at(camera.province);
		if(!province.pixel_count || camera.province >= imported.source_to_map.size())
			throw std::runtime_error("Water capture province is missing");
		const auto compact = imported.source_to_map[camera.province];
		if(!compact || compact < province::to_map_id(view.state.province_definitions.first_sea_province))
			throw std::runtime_error("Water capture province is not water");
		const auto x = unsigned(province.centroid_x), y = unsigned(province.centroid_y);
		view.state.map_state.zoom = camera.zoom;
		position = {(x + .5f) / map.width, (float(y) + camera.row_offset + .5f) / map.height};
		view.pin_anchor(position, {view.width * .5f, view.height * .5f});
		position = view.state.map_state.pos;
		view.markers = false;
		view.captions = false;
		view.sites = false;
		view.outlines = false;
		view.show_rivers = false;
		view.terrain = false;
		view.terrain_mix = 0.f;
		view.clock.pause(true);
		view.selected = 0;
		if(view.country || view.state.local_player_nation)
			throw std::runtime_error("Water capture requires an unselected country");

		// Every compared pixel must resolve to the chosen water province.
		half_width = 112;
		half_height = 64;
		const auto regions_are_water = [&] {
			for(int dy = -half_height; dy < half_height; ++dy)
				for(int dx = -half_width; dx < half_width; ++dx)
					if(view.pick(view.width / 2 + dx, view.height / 2 + dy) != compact) return false;
			return true;
		};
		while(half_width >= 28 && !regions_are_water()) {
			half_width /= 2;
			half_height /= 2;
		}
		if(half_width < 28) throw std::runtime_error("Cannot isolate all-water capture for province " + std::to_string(camera.province));
		pixels.resize(size_t(2 * half_width) * (2 * half_height) * 4);
		previous.clear();
		sample = 0;
		multi_step_pixels = 0;
		start = real_clock::now();
		deadline = start + period;
	}

	bool due(real_clock::time_point now) const { return now >= deadline; }

	template<class Preview>
	void read(Preview& view) {
		auto const& camera = cameras.at(camera_index);
		if(view.state.map_state.pos != position || view.state.map_state.zoom != camera.zoom ||
				view.clock.running || view.country || view.selected || view.terrain_mix != 0.f)
			throw std::runtime_error("Camera or scenario changed during water capture");
		const auto enabled = glGetUniformLocation(view.program, "water_surface");
		const auto time = glGetUniformLocation(view.program, "wave_time");
		const auto rate = glGetUniformLocation(view.program, "wave_clock_rate");
		GLint active = 0;
		GLfloat shader_time = -1.f, shader_rate = -1.f;
		if(enabled >= 0) glGetUniformiv(view.program, enabled, &active);
		if(time >= 0) glGetUniformfv(view.program, time, &shader_time);
		if(rate >= 0) glGetUniformfv(view.program, rate, &shader_rate);
		if(!active || shader_rate != view.water_clock_rate || shader_time != view.wave_time || (sample && shader_time <= prior_wave_time))
			throw std::runtime_error("Live water material or clock is inactive");
		prior_wave_time = shader_time;
		if(sample == 0) {
			struct texture_binding { char const* uniform; GLint slot; GLenum binding; GLuint handle; };
			const std::array inputs{
				texture_binding{"water_color", 3, GL_TEXTURE_BINDING_2D, view.map_layers[1]},
				texture_binding{"terrain_color", 2, GL_TEXTURE_BINDING_2D, view.drawn_terrain_palette},
				texture_binding{"bathymetry", 10, GL_TEXTURE_BINDING_2D, view.relief.depth_texture()},
				texture_binding{"waves", 11, GL_TEXTURE_BINDING_2D, view.wave_normal},
				texture_binding{"wave_noise", 12, GL_TEXTURE_BINDING_2D, view.wave_noise},
				texture_binding{"water_reflections", 14, GL_TEXTURE_BINDING_CUBE_MAP, view.reflection}
			};
			GLint old_slot = 0;
			glGetIntegerv(GL_ACTIVE_TEXTURE, &old_slot);
			for(auto const& input : inputs) {
				const auto location = glGetUniformLocation(view.program, input.uniform);
				if(view.refraction.source_shading && input.slot == 11) {
					if(location >= 0 || input.handle) throw std::runtime_error("Source wave shader still uses the flat water normal");
					continue;
				}
				GLint unit = -1, bound = 0;
				if(location >= 0) glGetUniformiv(view.program, location, &unit);
				glActiveTexture(GL_TEXTURE0 + input.slot);
				glGetIntegerv(input.binding, &bound);
				if(!input.handle || unit != input.slot || GLuint(bound) != input.handle)
					throw std::runtime_error(std::string("Water texture binding mismatch: ") + input.uniform);
				if(input.binding == GL_TEXTURE_BINDING_CUBE_MAP) {
					if(bool(glIsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS)) != view.seamless_water_reflections)
						throw std::runtime_error("Water reflection sampler used the wrong cube edge filtering");
					glGetTexParameterfv(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LOD, &reflection_mip_limit);
					if(view.water.reflection_mip_limit && reflection_mip_limit != view.close_reflection_mip_limit(camera.zoom))
						throw std::runtime_error("Water reflection sampler did not use the selected mip limit");
				}
			}
			glActiveTexture(GLenum(old_slot));
		}
		glReadPixels(view.width / 2 - half_width, view.dock() + view.height / 2 - half_height,
			2 * half_width, 2 * half_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		const auto file = std::wstring(camera.name) + L"-" + std::to_wstring(sample) + L".bmp";
		view.capture(directory / file);
	}

	template<class Preview>
	bool presented(Preview& view, imported_eu4 const& imported, real_clock::time_point now, double cpu_draw, double swap) {
		size_t changed = 0, changed_2plus = 0, absolute = 0;
		int peak = 0;
		if(!previous.empty()) for(size_t i = 0; i < pixels.size(); i += 4) {
			int pixel_peak = 0;
			for(size_t c = 0; c < 3; ++c) {
				const auto diff = std::abs(int(pixels[i + c]) - int(previous[i + c]));
				absolute += diff;
				pixel_peak = std::max(pixel_peak, diff);
			}
			changed += pixel_peak != 0;
			changed_2plus += pixel_peak >= 2;
			peak = std::max(peak, pixel_peak);
		}
		auto const& camera = cameras.at(camera_index);
		manifest << simple_fs::native_to_utf8(camera.name) << '\t' << sample << '\t' << camera.province << '\t'
			<< position.x << '\t' << position.y << '\t' << camera.zoom << '\t' << view.width << '\t' << view.height << '\t'
			<< 2 * half_width << '\t' << 2 * half_height << '\t'
			<< std::chrono::duration<double, std::milli>(now - start).count() << '\t' << view.wave_time << '\t'
			<< view.water_clock_rate << '\t' << reflection_mip_limit << '\t' << changed << '\t' << changed_2plus << '\t' << double(absolute) / (3 * (pixels.size() / 4))
			<< '\t' << peak << '\t' << cpu_draw << '\t' << swap << '\n';
		if(!manifest) throw std::runtime_error("Cannot write water capture metrics");
		multi_step_pixels += changed_2plus;
		previous.swap(pixels);
		pixels.resize(previous.size());
		deadline = now + period;
		if(++sample != sample_count) return false;
		const auto comparisons = size_t(sample_count - 1) * (pixels.size() / 4);
		if(multi_step_pixels * 50 < comparisons)
			throw std::runtime_error("Water motion fell below the live verification threshold in " +
				simple_fs::native_to_utf8(camera.name));
		if(++camera_index == cameras.size()) return true;
		prepare(view, imported);
		return false;
	}
};
}
}
