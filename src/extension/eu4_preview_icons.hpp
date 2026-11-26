#pragma once
#include "mercator/eu4/data_files.hpp"
#include "mercator/eu4/script.hpp"
#include <charconv>
#include <map>
#include <string>

namespace extension {

// Icon atlases in the installed interface are indexed by definitions in common/.
// A religion names its own frame with `icon = N` (1-based). Trade goods are
// framed in declaration order, which the installed resource strip follows.
using preview_icon_index = std::map<std::string, unsigned, std::less<>>;

template<class Read>
preview_icon_index read_preview_religion_icons(mercator::eu4::DataFiles const& files, Read read_text) {
	preview_icon_index icons;
	for(auto const& entry : files.list("common/religions", ".txt")) {
		const auto path = files.resolve(entry);
		const auto doc = mercator::eu4::script::parse(read_text(path), mercator::eu4::display_path(path));
		for(const auto group : doc.children(0)) {
			if(!doc.nodes[group].block) continue;
			for(const auto religion : doc.children(group)) {
				if(!doc.nodes[religion].block || doc.nodes[religion].key.empty()) continue;
				const auto icon = doc.scalar(religion, "icon");
				unsigned value = 0;
				const auto parsed = std::from_chars(icon.data(), icon.data() + icon.size(), value);
				if(icon.empty() || parsed.ec != std::errc{} || parsed.ptr != icon.data() + icon.size() || !value || value > 4096) continue;
				icons.insert_or_assign(std::string(doc.nodes[religion].key), value);
			}
		}
	}
	return icons;
}

template<class Read>
preview_icon_index read_preview_trade_goods_order(mercator::eu4::DataFiles const& files, Read read_text) {
	preview_icon_index order;
	unsigned next = 0;
	for(auto const& entry : files.list("common/tradegoods", ".txt")) {
		const auto path = files.resolve(entry);
		const auto doc = mercator::eu4::script::parse(read_text(path), mercator::eu4::display_path(path));
		for(const auto good : doc.children(0))
			if(doc.nodes[good].block && !doc.nodes[good].key.empty() && order.try_emplace(std::string(doc.nodes[good].key), next).second)
				++next;
	}
	return order;
}

// Returns a 1-based frame reference, or 0 when the key has no installed icon.
inline unsigned preview_icon_lookup(preview_icon_index const& index, std::string_view key, unsigned offset) {
	const auto found = index.find(key);
	return found == index.end() ? 0u : found->second + offset;
}

} // namespace extension
