#include "eu4_ui_parse.hpp"
#include "gui_bitmap_font.hpp"
#include <iostream>
#include <sstream>

using namespace extension;
using namespace mercator::eu4;

static void expect(bool passed, char const* message) {
	if(!passed) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
	try {
		expect(argc == 2, "Expected synthetic fixture directory");
		const std::filesystem::path root(argv[1]);
		const auto base = root / "base";
		const auto overlay = root / "overlay";
		const auto load_layout = [](DataFiles const& files) {
			return parse_preview_ui(read_ui_script(files.resolve("interface/mercator_campaign.gui")));
		};
		const DataFiles vanilla(base);
		const DataFiles layered(base, {read_mounted_mod(overlay / "descriptor.mod", overlay)});
		const auto original = load_layout(vanilla), replacement = load_layout(layered);
		const auto toolbar = original.find(0, "mercator_campaign");
		const auto other = replacement.find(0, "mercator_campaign");
		expect(toolbar && other && original.source != replacement.source, "External mod layout did not override the base file");
		const auto viewport = ui::layout_rect{0, 0, 828, 1066};
		const auto measure = [](preview_ui_document const& document, uint32_t root_id) {
			return [&document, root_id](size_t i, ui::layout_item) {
				auto const& widget = document.widgets[i];
				return ui::widget_metrics{widget.width ? widget.width : 20, widget.height ? widget.height : 20,
					widget.parent != root_id && document.widgets[widget.parent].kind == preview_widget_kind::list ? 20 : 0,
					widget.condition != "hidden"};
			};
		};
		std::vector<ui::layout_item> positions, alternative;
		const auto mount = [&](preview_ui_document const& doc, uint32_t node, auto& into) {
			auto const& root_widget = doc.widgets[node];
			const auto placed = ui::place_widget(root_widget, {viewport, viewport}, 2.f, root_widget.width, root_widget.height);
			ui::layout_subtree(std::span<const preview_widget>(doc.widgets), node, placed, 2.f, into, measure(doc, node));
		};
		mount(original, toolbar, positions);
		mount(replacement, other, alternative);
		const auto start = original.find(toolbar, "title"), changed = replacement.find(other, "title");
		expect(start && changed && positions[start - toolbar].bounds != alternative[changed - other].bounds,
			"External layout did not change the rendered coordinates");
		expect(replacement.widgets[changed].binding == "inspector_title" && replacement.widgets[changed].font == "Custom18",
			"Data binding or font not parsed");
		const auto list = original.find(toolbar, "list");
		const auto item = original.find(list, "row");
		expect(list && item && positions[item - toolbar].bounds.top == positions[list - toolbar].bounds.top - 20 &&
			positions[item - toolbar].clip.top == positions[list - toolbar].bounds.top,
			"List scrolled outside its own viewport");
		const auto hidden = original.find(toolbar, "hidden_card");
		const auto hidden_child = original.find(hidden, "label");
		expect(!positions[hidden_child - toolbar].visible, "Child visibility ignored the parent");
		const auto base_art = read_ui_script(vanilla.resolve("interface/synthetic.gfx"));
		const auto overlay_art = read_ui_script(layered.resolve("interface/synthetic.gfx"));
		expect(base_art.source != overlay_art.source && overlay_art.scalar(2, "texturefile") == "gfx/interface/replacement.tga" &&
			overlay_art.scalar(2, "noOfFrames") == "3", "GFX override did not resolve from the same layer");
		expect(ui::horizontal_atlas(51, 3, 2) == ui::atlas_frame{34,17} &&
			!ui::horizontal_atlas(51, 2, 1) && !ui::horizontal_atlas(51, 3, 3), "Atlas frame bounds are invalid");
		expect(ui::sliced_axis(0, 200, 96, 32, 32) == 0 &&
			ui::sliced_axis(31, 200, 96, 32, 32) == 31 &&
			ui::sliced_axis(100, 200, 96, 32, 32) == 48 &&
			ui::sliced_axis(199, 200, 96, 32, 32) == 95 &&
			ui::sliced_axis(1, 2, 96, 32, 32) == 48,
			"Scalable backdrop did not preserve corners or handle undersized targets");
		const auto decorated = parse_preview_ui(script::parse(
			"guiTypes = { windowType = { name = sample mercator_backdrop = frame mercator_style = surface } }"));
		expect(decorated.widgets[1].backdrop == "frame" && decorated.widgets[1].style == "surface",
			"External layout did not retain its skin declarations");
		const std::array buttons{ui::target_region<int>{{0,0,20,20},1}, ui::target_region<int>{{5,5,25,25},2},
			ui::target_region<int>{{5,5,25,25},3,false}};
		expect(ui::hit_test<int>(buttons, 6, 6) == 2 && ui::hit_test<int>(buttons, 6, 6, true) == 3,
			"Hit test did not respect clipping, order and disabled state");
		expect(ui::next_focus<int>(buttons, 1, false) == 2 && ui::next_focus<int>(buttons, 1, true) == 2 &&
			ui::scroll_origin(5, 11, 4, 8) == 7 && ui::scroll_origin(5, 11, 4, -8) == 0,
			"Keyboard navigation or list scroll bounds are incorrect");
		std::ifstream metrics(root / "Synthetic.fnt");
		ui::bitmap_font_metrics font;
		expect(font.load(metrics, 32, 32) && font.measure(L"AB") == 13 && font.measure(L"Z") < 0,
			"Bitmap font advances, kerning, or missing-glyph behavior failed");
		std::cout << "Synthetic external layouts, layering, bindings, input, scrolling, atlas and bitmap font passed\n";
		return 0;
	} catch(std::exception const& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
