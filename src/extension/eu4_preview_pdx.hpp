#pragma once

namespace extension {
namespace {
struct pdx_vertex { glm::vec3 position, normal; glm::vec2 uv, tint_uv; glm::vec4 tangent; };
struct pdx_part {
	std::vector<pdx_vertex> vertices;
	std::vector<uint32_t> triangles;
	std::string diffuse, normal, specular, shader;
	unsigned lod = 0;
	bool has_tint_uv = false;
	// Skinned meshes: up to four bone indices (UINT32_MAX for none) and weights per vertex.
	std::vector<glm::uvec4> skin_bones;
	std::vector<glm::vec4> skin_weights;
};
struct pdx_property { char type = 0; std::string_view bytes; };

class pdx_binary {
	std::string_view data;
	size_t position = 0;

	uint32_t number() {
		const uint32_t result = word(data, position);
		position += 4;
		return result;
	}
	std::string_view take(size_t length) {
		if(length > data.size() - position) throw std::runtime_error("Truncated PDX asset");
		auto value = data.substr(position, length);
		position += length;
		return value;
	}
	char next() { return take(1).front(); }

public:
	explicit pdx_binary(std::string_view view) : data(view) {
		if(take(4) != "@@b@") throw std::runtime_error("Unsupported PDX binary signature");
	}
	static uint32_t word(std::string_view bytes, size_t offset) {
		if(offset > bytes.size() || bytes.size() - offset < 4) throw std::runtime_error("Truncated PDX asset word");
		uint32_t value = 0;
		for(unsigned i = 0; i < 4; ++i) value |= uint32_t(static_cast<unsigned char>(bytes[offset + i])) << (i * 8);
		return value;
	}
	static float real(std::string_view bytes, size_t offset) {
		return std::bit_cast<float>(word(bytes, offset));
	}

	template<class Object, class Property>
	void read(Object object, Property property) {
		std::vector<std::string_view> path;
		while(position < data.size()) {
			const char marker = next();
			if(marker == '[') {
				unsigned depth = 1;
				while(position < data.size() && data[position] == '[') { ++position; ++depth; }
				const auto nul = data.find('\0', position);
				if(nul == data.npos || depth > path.size() + 1 || depth > 32 || nul == position)
					throw std::runtime_error("Invalid PDX object hierarchy");
				path.resize(depth - 1);
				path.push_back(take(nul - position));
				++position;
				object(path);
				continue;
			}
			if(marker != '!') throw std::runtime_error("Invalid PDX asset token");
			const auto key = take(static_cast<unsigned char>(next()));
			const char type = next();
			const auto count = number();
			if(type == 's') {
				if(count != 1) throw std::runtime_error("Unsupported PDX string array");
				auto value = take(number());
				if(!value.empty() && value.back() == '\0') value.remove_suffix(1);
				property(path, key, pdx_property{type, value});
			} else if(type == 'f' || type == 'i') {
				if(count > (data.size() - position) / 4) throw std::runtime_error("Invalid PDX array length");
				property(path, key, pdx_property{type, take(size_t(count) * 4)});
			} else throw std::runtime_error("Unsupported PDX property type");
		}
	}
};

inline std::string read_pdx_asset(std::filesystem::path const& path, uintmax_t maximum = 32 * 1024 * 1024) {
	std::error_code ec;
	const auto size = std::filesystem::file_size(path, ec);
	if(ec || !size || size > maximum) return {};
	std::string input(size_t(size), '\0');
	std::ifstream stream(path, std::ios::binary);
	if(!stream.read(input.data(), std::streamsize(input.size()))) return {};
	return input;
}

inline std::vector<pdx_part> read_pdx_static_mesh(std::string_view asset, bool finest_only = false) {
	struct attributes {
		std::string_view positions, normals, uv, tint_uv, tangents, triangles, diffuse, normal, specular, shader;
		std::string_view skin_ix, skin_w;
		unsigned lod = 0, influences = 0;
	};
	std::vector<attributes> forms;
	unsigned lod = 0;
	pdx_binary(asset).read([&](auto const& path) {
		if(path.size() == 2 && path[0] == "object") {
			lod = 0;
			constexpr std::string_view lod_prefix = "lodShape";
			if(path[1].starts_with(lod_prefix) && path[1].size() > lod_prefix.size()) {
				const auto ch = path[1][lod_prefix.size()];
				if(ch >= '0' && ch <= '9') lod = unsigned(ch - '0');
			}
		}
		if(path.size() == 3 && path[0] == "object" && path[2] == "mesh") forms.emplace_back().lod = lod;
	}, [&](auto const& path, std::string_view key, pdx_property value) {
		if(path.size() == 2 && path[0] == "object" && key == "lod" && value.type == 'i')
			lod = pdx_binary::word(value.bytes, 0);
		if(forms.empty() || path.size() < 3 || path[0] != "object" || path[2] != "mesh") return;
		auto& form = forms.back();
		if(path.size() == 3 && value.type == 'f') {
			if(key == "p") form.positions = value.bytes;
			if(key == "n") form.normals = value.bytes;
			if(key == "u0") form.uv = value.bytes;
			if(key == "u1") form.tint_uv = value.bytes;
			if(key == "ta") form.tangents = value.bytes;
		}
		if(path.size() == 3 && value.type == 'i' && key == "tri") form.triangles = value.bytes;
		if(path.size() == 4 && path[3] == "skin") {
			if(key == "bones" && value.type == 'i') form.influences = pdx_binary::word(value.bytes, 0);
			if(key == "ix" && value.type == 'i') form.skin_ix = value.bytes;
			if(key == "w" && value.type == 'f') form.skin_w = value.bytes;
		}
		if(path.size() == 4 && path[3] == "material" && value.type == 's') {
			if(key == "diff") form.diffuse = value.bytes;
			if(key == "n") form.normal = value.bytes;
			if(key == "spec") form.specular = value.bytes;
			if(key == "shader") form.shader = value.bytes;
		}
	});
	std::vector<pdx_part> parts;
	for(auto const& form : forms) {
		if(form.shader == "Collision" || (finest_only && form.lod)) continue;
		const auto count = form.positions.size() / 12;
		if(!count || count > 1'000'000 || form.positions.size() % 12 || form.normals.size() != count * 12 ||
				form.uv.size() != count * 8 || form.triangles.empty() || form.triangles.size() % 12 || form.diffuse.empty())
			throw std::runtime_error("Invalid PDX mesh attribute layout");
		auto& part = parts.emplace_back();
		part.diffuse = form.diffuse;
		part.normal = form.normal;
		part.specular = form.specular;
		part.shader = form.shader;
		part.lod = form.lod;
		part.has_tint_uv = !form.tint_uv.empty();
		if((!form.tint_uv.empty() && form.tint_uv.size() != count * 8) ||
				(!form.tangents.empty() && form.tangents.size() != count * 16))
			throw std::runtime_error("Invalid PDX auxiliary vertex channels");
		part.vertices.reserve(count);
		for(size_t i = 0; i < count; ++i) {
			const auto vector = [i](std::string_view values) {
				return glm::vec3(pdx_binary::real(values, i * 12), pdx_binary::real(values, i * 12 + 4),
					pdx_binary::real(values, i * 12 + 8));
			};
			const glm::vec2 uv{pdx_binary::real(form.uv, i * 8), pdx_binary::real(form.uv, i * 8 + 4)};
			const auto point = vector(form.positions), normal = vector(form.normals);
			if(!std::isfinite(glm::dot(point, point)) || !std::isfinite(glm::dot(normal, normal)) || !std::isfinite(glm::dot(uv, uv)))
				throw std::runtime_error("Nonfinite PDX vertex");
			glm::vec2 tint_uv(.5f);
			glm::vec4 tangent(0.f);
			if(!form.tint_uv.empty()) tint_uv = {pdx_binary::real(form.tint_uv, i * 8), pdx_binary::real(form.tint_uv, i * 8 + 4)};
			if(!form.tangents.empty()) for(unsigned channel = 0; channel < 4; ++channel)
				tangent[channel] = pdx_binary::real(form.tangents, i * 16 + channel * 4);
			if(!std::isfinite(glm::dot(tint_uv, tint_uv)) || !std::isfinite(glm::dot(tangent, tangent)))
				throw std::runtime_error("Nonfinite PDX material input");
			part.vertices.push_back({point, normal, uv, tint_uv, tangent});
		}
		// `bones` is the most influences any vertex uses; the index and weight arrays keep four slots per vertex.
		const size_t influences = 4;
		if(form.influences && form.influences <= 4 && form.skin_ix.size() == count * influences * 4 && form.skin_w.size() == count * influences * 4) {
			part.skin_bones.assign(count, glm::uvec4(UINT32_MAX));
			part.skin_weights.assign(count, glm::vec4(0.f));
			for(size_t i = 0; i < count; ++i)
				for(size_t k = 0; k < influences; ++k) {
					part.skin_bones[i][int(k)] = pdx_binary::word(form.skin_ix, (i * influences + k) * 4);
					part.skin_weights[i][int(k)] = pdx_binary::real(form.skin_w, (i * influences + k) * 4);
				}
		}
		part.triangles.reserve(form.triangles.size() / 4);
		for(size_t j = 0; j < form.triangles.size(); j += 4) {
			const auto index = pdx_binary::word(form.triangles, j);
			if(index >= count) throw std::runtime_error("PDX triangle index outside mesh");
			part.triangles.push_back(index);
		}
	}
	if(parts.empty()) throw std::runtime_error("No supported surfaces in PDX mesh");
	return parts;
}
}
}
