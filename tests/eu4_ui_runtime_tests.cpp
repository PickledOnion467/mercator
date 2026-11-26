#include "eu4_ui_parse.hpp"
#include "eu4_preview_history.hpp"
#include "gui_bitmap_font.hpp"
#include "gui_text_bindings.hpp"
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
		// Mercator layout extensions: subtree scale, viewport fitting, sprite regions, ink and padding.
		const auto styled = parse_preview_ui(script::parse(
			"guiTypes = { windowType = { name = host size = { x = 400 y = 300 } "
			"containerWindowType = { name = panel orientation = LOWER_LEFT position = { x = 10 y = -210 } size = { x = 200 y = 200 } "
			"mercator_scale = 0.5 mercator_fit = yes "
			"iconType = { name = art position = { x = 20 y = 40 } size = { x = 100 y = 60 } "
			"mercator_source = { x = 0 y = -14 } mercator_source_size = { x = 4096 y = 14 } } "
			"instantTextBoxType = { name = label size = { x = 80 y = 20 } mercator_color = \"246 232 196\" "
			"mercator_padding = { x = 3 y = 2 } mercator_shadow = yes mercator_text_size = 15 } } "
			"containerWindowType = { name = tall position = { x = 0 y = 0 } size = { x = 100 y = 1000 } mercator_fit = yes } } }"));
		const auto host = styled.find(0, "host"), panel = styled.find(host, "panel");
		const auto art = styled.find(panel, "art"), label = styled.find(panel, "label"), tall = styled.find(host, "tall");
		expect(styled.widgets[panel].subtree_scale == .5f && styled.widgets[panel].fit_parent && !styled.widgets[art].fit_parent,
			"Subtree scale or fit flag not parsed");
		expect(styled.widgets[art].source == ui::layout_rect{0, -14, 4096, 0},
			"Sprite source region not parsed with an edge-relative origin");
		expect(styled.widgets[label].color == std::optional<uint32_t>{246u | 232u << 8 | 196u << 16} &&
			styled.widgets[label].padding_x == 3 && styled.widgets[label].padding_y == 2 &&
			styled.widgets[label].shadow && styled.widgets[label].text_size == 15,
			"Text ink, padding, shadow or size not parsed");
		expect(!preview_ui_color("300 0 0") && !preview_ui_color("1 2") && !preview_ui_color("1 2 3 4") &&
			preview_ui_color("0, 0, 255") == std::optional<uint32_t>{255u << 16}, "Malformed colors were accepted");
		{
			const ui::layout_rect screen{0, 0, 400, 300};
			std::vector<ui::layout_item> placed;
			ui::layout_subtree(std::span<const preview_widget>(styled.widgets), host, ui::layout_item{screen, screen}, 2.f, placed,
				[&](size_t i, ui::layout_item) {
					auto const& w = styled.widgets[i];
					return ui::widget_metrics{w.width, w.height, 0, true};
				});
			// Panel: scale 2 * 0.5 = 1 per unit, anchored to the lower-left of the 400x300 host.
			expect(placed[panel - host].bounds == ui::layout_rect{10, 90, 210, 290} && placed[panel - host].scale == 1.f,
				"Subtree scale did not apply to the window");
			expect(placed[art - host].bounds == ui::layout_rect{30, 130, 130, 190} && placed[art - host].scale == 1.f,
				"Subtree scale did not reach descendant positions and sizes");
			// A 1000-unit window at scale 2 shrinks to the 300-pixel host height.
			expect(placed[tall - host].bounds.height() == 300 && placed[tall - host].bounds.width() == 30,
				"Fit-to-parent did not keep an oversized window inside its parent");
		}
		expect(ui::fitted_scale(1.5f, {0, 0, 590, 590}, 4, -458, 488, 454) < 1.5f &&
			ui::fitted_scale(1.f, {0, 0, 3440, 1440}, 4, -458, 488, 454) == 1.f,
			"Fitted scale must only ever shrink a window");
		// A fit margin keeps a lower-anchored window clear of a strip along the top of its parent.
		expect(ui::fitted_scale(1.f, {0, 0, 1100, 590}, 0, -730, 830, 730, 0, 96) == (590.f - 96.f) / 730.f &&
			ui::fitted_scale(1.f, {0, 0, 1920, 1080}, 0, -730, 830, 730, 0, 96) == 1.f &&
			ui::fitted_scale(1.5f, {0, 0, 3440, 1440}, 0, -730, 830, 730, 0, 96) == 1.5f,
			"Fit margin was not reserved, or shrank a window that already fits");
		{
			const auto responsive = parse_preview_ui(mercator::eu4::script::parse(
				"guiTypes = { windowType = { name = host size = { x = 400 y = 300 } mercator_fit = yes "
				"mercator_fit_margin = { x = 0 y = 96 } mercator_fill = \"10 20 30 128\" "
				"containerWindowType = { name = pane mercator_min_viewport = { x = 1280 y = 0 } "
				"iconType = { name = slot size = { x = 48 y = 48 } mercator_sprite_binding = province_building_1 "
				"mercator_when = province_building_1 } } } }", "responsive-ui"));
			const auto host = responsive.find(0, "host"), pane = responsive.find(host, "pane"), slot = responsive.find(pane, "slot");
			expect(responsive.widgets[host].fit_margin_y == 96 && responsive.widgets[host].fit_margin_x == 0,
				"Fit margin not parsed");
			expect(responsive.widgets[host].fill == std::optional<uint32_t>{10u | 20u << 8 | 30u << 16} &&
				responsive.widgets[host].fill_alpha == 128, "Translucent panel fill not parsed");
			expect(responsive.widgets[pane].min_viewport_x == 1280 && responsive.widgets[pane].min_viewport_y == 0,
				"Responsive minimum viewport not parsed");
			expect(responsive.widgets[slot].sprite_binding == "province_building_1" && responsive.widgets[slot].sprite.empty(),
				"Data-named sprite binding not parsed");
			uint8_t alpha = 0;
			expect(preview_ui_color("1 2 3", &alpha) && alpha == 255 && preview_ui_color("1 2 3 4", &alpha) && alpha == 4 &&
				!preview_ui_color("1 2 3 256", &alpha), "Optional alpha component handled incorrectly");
		}
		{
			// Dated history replay: undated facts, then dated blocks up to the start date in order.
			const auto history = mercator::eu4::script::parse(
				"capital = \"Londinium\" fort_15th = yes center_of_trade = 1 seat_in_parliament = yes marketplace = no "
				"1300.1.1 = { capital = \"London\" center_of_trade = 2 } "
				"1444.11.11 = { marketplace = yes } 1444.11.12 = { fort_15th = no seat_in_parliament = no }", "history");
			const std::vector<std::string> buildings{"marketplace", "fort_15th", "temple"};
			const auto record = historical_province_record(history, 14441111, buildings);
			expect(record.capital == "London" && record.center_of_trade == 2 && record.parliament &&
				record.buildings == std::vector<std::string>{"marketplace", "fort_15th"},
				"Province history replay applied the wrong dated capital, trade centre, parliament or buildings");
			expect(historical_fort_level(history, 14441111) == 1 && historical_fort_level(history, 14441112) == 0,
				"Fort level ignored a later dated removal");
		}
		const auto bound = ui::expand_bindings(std::wstring_view(L"Religion: {religion} {missing} {"),
			[](std::wstring_view key) -> std::optional<std::wstring_view> {
				if(key == L"religion") return std::wstring_view(L"Catholic");
				return std::nullopt;
			});
		expect(bound == L"Religion: Catholic {missing} {", "Tooltip binding expansion failed");
		std::ifstream metrics(root / "Synthetic.fnt");
		ui::bitmap_font_metrics font;
		expect(font.load(metrics, 32, 32) && font.measure(L"AB") == 13 && font.measure(L"Z") < 0,
			"Bitmap font advances, kerning, or missing-glyph behavior failed");
		std::cout << "Synthetic external layouts, layering, bindings, input, scrolling, atlas, bitmap font, "
			"subtree scale, fitting, fit margins, sprite regions, data-named sprites, translucent fills, responsive panes, "
			"text styling, tooltip bindings and province history replay passed\n";
		return 0;
	} catch(std::exception const& error) {
		std::cerr << error.what() << '\n';
		return 1;
	}
}
