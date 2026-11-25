#pragma once

namespace extension {
namespace {
#ifdef MERCATOR_EU4_PREVIEW
template<class Preview>
void capture_map_parity(Preview& view, imported_eu4 const& imported, std::filesystem::path const& directory,
		std::chrono::steady_clock::duration import_time, std::chrono::steady_clock::duration init_time) {
	std::filesystem::create_directories(directory);
	std::ofstream manifest(directory / "captures.tsv");
	if(!manifest) throw std::runtime_error("Cannot open map parity capture manifest");
	manifest.imbue(std::locale::classic());
	manifest << "# scenario=1444-11-11\timport_ms=" << std::chrono::duration<double, std::milli>(import_time).count()
		<< "\tready_ms=" << std::chrono::duration<double, std::milli>(init_time).count()
		<< "\trenderer=" << glGetString(GL_RENDERER) << "\n"
		<< "name\tmode\tprovince_anchor\tu\tv\tzoom\twidth\theight\tlabels\tsites\tcpu_submit_ms\tgpu_ms\tdraw_calls\n";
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
		target{L"pacific", 0, 1.55f, {.98f, .54f}}, target{L"wrap-seam", 0, 9.f, {.002f, .47f}}};
	const auto& sdk = imported.snapshot;
	GLuint timer = 0;
	glGenQueries(1, &timer);
	view.markers = false;
	view.sites = true;
	const auto times = [&] {
		view.draw();
		glFinish();
		double submit = 0., gpu = 0.;
		constexpr int frames = 6;
		for(int frame = 0; frame < frames; ++frame) {
			glBeginQuery(GL_TIME_ELAPSED, timer);
			const auto before = std::chrono::steady_clock::now();
			view.draw();
			submit += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
			glEndQuery(GL_TIME_ELAPSED);
			GLuint64 nanos = 0;
			glGetQueryObjectui64v(timer, GL_QUERY_RESULT, &nanos);
			gpu += double(nanos) / 1'000'000.;
		}
		return std::pair{submit / frames, gpu / frames};
	};
	for(auto const& entry : cases) {
		glm::vec2 anchor = entry.center;
		if(entry.id) {
			auto const& area = sdk.map.provinces.at(entry.id);
			if(!area.pixel_count) throw std::runtime_error("Parity capture anchor is missing from the installed map");
			anchor = {float(area.centroid_x) / sdk.map.width, float(area.centroid_y) / sdk.map.height};
		}
		view.state.map_state.pos = anchor;
		view.state.map_state.zoom = entry.zoom;
		for(bool terrain : {false, true}) {
			view.terrain = terrain;
			view.terrain_mix = terrain ? 1.f : 0.f;
			view.captions = !terrain && view.captions_loaded && entry.zoom < 8.f;
			const auto [submit, gpu] = times();
			const auto mode = terrain ? L"terrain" : L"political";
			view.capture(directory / (std::wstring(entry.name) + L"-" + mode + L".bmp"));
			manifest << simple_fs::native_to_utf8(entry.name) << '\t' << simple_fs::native_to_utf8(mode) << '\t'
				<< entry.id << '\t' << anchor.x << '\t' << anchor.y << '\t' << entry.zoom << '\t'
				<< view.width << '\t' << view.height << '\t' << view.captions << "\t1\t" << submit << '\t' << gpu
				<< '\t' << view.draw_calls << '\n';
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
	glDeleteQueries(1, &timer);
	PROCESS_MEMORY_COUNTERS memory{};
	K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
	manifest << "# peak_working_set_bytes=" << memory.PeakWorkingSetSize << '\n';
	if(!manifest || glGetError() != GL_NO_ERROR) throw std::runtime_error("Parity capture or GPU measurement failed");
}
#endif
}
}
