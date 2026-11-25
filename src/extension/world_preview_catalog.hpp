#pragma once

namespace extension {
struct preview_country {
	dcon::nation_id nation{};
	std::wstring label, name;
	std::string tag;
	std::filesystem::path flag;
	uint16_t capital = 0;
	glm::vec2 position{};
	glm::vec2 label_anchor{};
	bool has_label_anchor = false;
	unsigned owned = 0;
};

enum class preview_site_type : unsigned { city = 2, port, fort };
struct preview_site {
	glm::vec2 position;
	unsigned original_id;
	preview_site_type type;
	unsigned level = 0, model = UINT_MAX;
	float rotation = 0.f;
};
struct preview_model {
	std::filesystem::path path;
	float scale;
};
struct preview_catalog {
	std::filesystem::path root, development_sprite;
	std::vector<preview_country> countries{1};
	std::vector<unsigned> owners{0};
	std::vector<std::wstring> names{L""};
	std::vector<int64_t> development{0};
	std::vector<preview_site> sites;
	std::vector<preview_model> models;
};
}
