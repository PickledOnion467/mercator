#pragma once
#include <glm/gtc/quaternion.hpp>

namespace extension {
namespace {
inline float pdx_number(std::string_view data, size_t item) {
	const auto value = pdx_binary::real(data, item * 4);
	if(!std::isfinite(value)) throw std::runtime_error("Nonfinite PDX transform");
	return value;
}
inline glm::mat4 pdx_transform(std::string_view translation, std::string_view rotation, std::string_view scale) {
	if(translation.size() != 12 || rotation.size() != 16 || (!scale.empty() && scale.size() != 4 && scale.size() != 12))
		throw std::runtime_error("Invalid PDX transform channel size");
	const glm::quat q{pdx_number(rotation, 3), pdx_number(rotation, 0), pdx_number(rotation, 1), pdx_number(rotation, 2)};
	if(glm::dot(q, q) < .00001f) throw std::runtime_error("Degenerate PDX rotation");
	auto out = glm::mat4_cast(glm::normalize(q));
	for(unsigned i = 0; i < 3; ++i) {
		const float factor = scale.empty() ? 1.f : pdx_number(scale, scale.size() == 4 ? 0 : i);
		out[i] *= factor;
		out[3][i] = pdx_number(translation, i);
	}
	return out;
}
struct pdx_motion {
	struct track {
		std::string_view name, channels;
		std::array<std::string_view, 3> initial;
		std::array<size_t, 3> offset{};
	};
	std::vector<track> tracks;
	std::array<std::string_view, 3> data;
	std::array<size_t, 3> bytes_per_frame{};
	unsigned frames = 0;
	float fps = 0.f;

	std::array<std::string_view, 3> channel_values(track const& bone, unsigned frame) const {
		std::array values = bone.initial;
		const std::array width{size_t(12), size_t(16), bone.initial[2].size()};
		constexpr std::array channels{'t', 'q', 's'};
		for(unsigned i = 0; i < width.size(); ++i) if(bone.channels.find(channels[i]) != bone.channels.npos)
			values[i] = data[i].substr(size_t(frame) * bytes_per_frame[i] + bone.offset[i], width[i]);
		return values;
	}
	glm::mat4 sample(track const& bone, unsigned frame) const {
		const auto values = channel_values(bone, frame);
		return pdx_transform(values[0], values[1], values[2]);
	}
	// Between two keyframes (the clip loops: the last blends into the first): translation and scale linearly, rotation by
	// the shorter slerp.
	glm::mat4 sample(track const& bone, float frame) const {
		const unsigned a = unsigned(frame) % frames, b = (a + 1) % frames;
		const float t = frame - std::floor(frame);
		if(t <= 0.f || frames < 2) return sample(bone, a);
		const auto va = channel_values(bone, a), vb = channel_values(bone, b);
		const auto quat = [](std::string_view r) { return glm::quat{pdx_number(r, 3), pdx_number(r, 0), pdx_number(r, 1), pdx_number(r, 2)}; };
		glm::quat qa = quat(va[1]), qb = quat(vb[1]);
		if(glm::dot(qa, qa) < .00001f || glm::dot(qb, qb) < .00001f) throw std::runtime_error("Degenerate PDX rotation");
		qa = glm::normalize(qa); qb = glm::normalize(qb);
		if(glm::dot(qa, qb) < 0.f) qb = -qb;
		auto out = glm::mat4_cast(glm::normalize(glm::slerp(qa, qb, t)));
		for(unsigned i = 0; i < 3; ++i) {
			const auto scale_of = [&](std::string_view sc) { return sc.empty() ? 1.f : pdx_number(sc, sc.size() == 4 ? 0 : i); };
			out[i] *= scale_of(va[2]) + (scale_of(vb[2]) - scale_of(va[2])) * t;
			out[3][i] = pdx_number(va[0], i) + (pdx_number(vb[0], i) - pdx_number(va[0], i)) * t;
		}
		return out;
	}
};
inline pdx_motion read_pdx_motion(std::string_view input) {
	pdx_motion motion;
	constexpr std::array<std::string_view, 3> keys{"t", "q", "s"};
	pdx_binary(input).read([&](auto const& path) {
		if(path.size() == 2 && path[0] == "info") motion.tracks.push_back({path[1], {}, {}, {}});
	}, [&](auto const& path, std::string_view key, pdx_property value) {
		if(path.size() == 1 && path[0] == "info") {
			if(key == "fps" && value.type == 'f') motion.fps = pdx_number(value.bytes, 0);
			if(key == "sa" && value.type == 'i') motion.frames = pdx_binary::word(value.bytes, 0);
		}
		if(path.size() == 2 && path[0] == "info" && key == "sa" && value.type == 's')
			motion.tracks.back().channels = value.bytes;
		for(unsigned i = 0; i < keys.size(); ++i) if(key == keys[i] && value.type == 'f') {
			if(path.size() == 2 && path[0] == "info") motion.tracks.back().initial[i] = value.bytes;
			if(path.size() == 1 && path[0] == "samples") motion.data[i] = value.bytes;
		}
	});
	if(!motion.frames || motion.frames > 10'000 || motion.fps <= 0.f || motion.tracks.empty())
		throw std::runtime_error("Invalid PDX animation clip");
	for(auto& bone : motion.tracks) {
		for(unsigned i = 0; i < keys.size(); ++i) {
			bone.offset[i] = motion.bytes_per_frame[i];
			if(bone.channels.find(keys[i]) != bone.channels.npos)
				motion.bytes_per_frame[i] += bone.initial[i].size();
		}
	}
	for(unsigned i = 0; i < keys.size(); ++i)
		if(motion.data[i].size() != motion.bytes_per_frame[i] * motion.frames)
			throw std::runtime_error("Invalid PDX animation sample array length");
	return motion;
}

// Poses a skinned mesh on the CPU at one frame of an animation clip, for map items drawn as static meshes (the flag).
// Bones without a track keep their bind pose; vertices without weights stay where they are.
using pdx_attachments = std::vector<std::pair<std::string, std::vector<pdx_part>>>; // locator -> attached mesh parts
inline void pose_pdx_parts(std::vector<pdx_part>& parts, std::string_view model, std::string_view animation, float frame,
		pdx_attachments const* attached = nullptr) {
	struct bone { std::string_view name, bind; uint32_t index = UINT32_MAX, parent = UINT32_MAX; };
	std::vector<bone> bones;
	struct locator { std::string_view name, parent, p, q; };
	std::vector<locator> locators;
	std::string_view shape;
	pdx_binary(model).read([&](auto const& path) {
		if(path.size() == 2 && path[0] == "locator") locators.push_back({path[1], {}, {}, {}});
		if(path.size() != 4 || path[0] != "object" || path[2] != "skeleton") return;
		if(shape.empty()) shape = path[1];
		if(path[1] == shape) bones.push_back({path[3], {}});
	}, [&](auto const& path, std::string_view key, pdx_property value) {
		if(path.size() == 4 && path[0] == "object" && path[1] == shape && path[2] == "skeleton") {
			auto& current = bones.back();
			if(key == "ix" && value.type == 'i') current.index = pdx_binary::word(value.bytes, 0);
			if(key == "pa" && value.type == 'i') current.parent = pdx_binary::word(value.bytes, 0);
			if(key == "tx" && value.type == 'f') current.bind = value.bytes;
		}
		if(path.size() == 2 && path[0] == "locator" && !locators.empty()) {
			if(key == "pa" && value.type == 's') locators.back().parent = value.bytes;
			if(key == "p" && value.type == 'f') locators.back().p = value.bytes;
			if(key == "q" && value.type == 'f') locators.back().q = value.bytes;
		}
	});
	if(bones.empty() || bones.size() > 1024) throw std::runtime_error("Invalid PDX rig");
	std::sort(bones.begin(), bones.end(), [](auto const& a, auto const& b) { return a.index < b.index; });
	const auto motion = read_pdx_motion(animation);
	frame = std::clamp(frame, 0.f, float(motion.frames) - .001f);
	std::vector<glm::mat4> inverse_bind(bones.size(), glm::mat4(1.f)), pose(bones.size(), glm::mat4(1.f));
	constexpr auto none = UINT32_MAX;
	for(size_t i = 0; i < bones.size(); ++i) {
		const auto& current = bones[i];
		if(current.index != i || current.bind.size() != 48 || (current.parent != none && current.parent >= i))
			throw std::runtime_error("Invalid PDX bind hierarchy");
		for(unsigned col = 0; col < 4; ++col) for(unsigned row = 0; row < 3; ++row)
			inverse_bind[i][col][row] = pdx_number(current.bind, col * 3 + row);
		const auto track = std::find_if(motion.tracks.begin(), motion.tracks.end(), [&](auto const& t) { return t.name == current.name; });
		glm::mat4 local;
		if(track != motion.tracks.end()) local = motion.sample(*track, frame);
		else {
			const auto rest = glm::inverse(inverse_bind[i]);
			local = current.parent == none ? rest : inverse_bind[current.parent] * rest;
		}
		pose[i] = current.parent == none ? local : pose[current.parent] * local;
	}
	std::vector<glm::mat4> skin(bones.size());
	for(size_t i = 0; i < bones.size(); ++i) skin[i] = pose[i] * inverse_bind[i];
	for(auto& part : parts) {
		if(part.skin_bones.size() != part.vertices.size()) continue;
		for(size_t v = 0; v < part.vertices.size(); ++v) {
			glm::mat4 blend(0.f);
			float total = 0.f;
			for(int k = 0; k < 4; ++k) {
				const auto b = part.skin_bones[v][k];
				const float w = part.skin_weights[v][k];
				if(b >= skin.size() || w <= 0.f) continue;
				blend += w * skin[b];
				total += w;
			}
			if(total <= 0.f) continue;
			blend /= total;
			auto& vertex = part.vertices[v];
			vertex.position = glm::vec3(blend * glm::vec4(vertex.position, 1.f));
			const glm::mat3 linear(blend);
			const auto normal = linear * vertex.normal;
			if(glm::dot(normal, normal) > 1e-12f) vertex.normal = glm::normalize(normal);
			const auto tangent = linear * glm::vec3(vertex.tangent);
			if(glm::dot(tangent, tangent) > 1e-12f) vertex.tangent = glm::vec4(glm::normalize(tangent), vertex.tangent.w);
		}
	}
	// Attached meshes (a weapon in the right hand) follow their locator's bone: bone pose x locator offset.
	if(attached)
		for(auto const& [name, meshes] : *attached) {
			const auto found = std::find_if(locators.begin(), locators.end(), [&](auto const& l) { return l.name == name; });
			// The attach point is a locator (offset from its parent bone) or, as for a unit's Right_hand_node, a bone itself.
			glm::mat4 world(1.f);
			if(found != locators.end() && found->p.size() == 12 && found->q.size() == 16) {
				const auto bone_at = std::find_if(bones.begin(), bones.end(), [&](auto const& b) { return b.name == found->parent; });
				world = (bone_at == bones.end() ? glm::mat4(1.f) : pose[size_t(bone_at - bones.begin())]) * pdx_transform(found->p, found->q, {});
			} else {
				const auto bone_at = std::find_if(bones.begin(), bones.end(), [&](auto const& b) { return b.name == name; });
				if(bone_at == bones.end()) continue;
				world = pose[size_t(bone_at - bones.begin())];
			}
			const glm::mat3 linear(world);
			for(auto part : meshes) {
				for(auto& vertex : part.vertices) {
					vertex.position = glm::vec3(world * glm::vec4(vertex.position, 1.f));
					const auto normal = linear * vertex.normal;
					if(glm::dot(normal, normal) > 1e-12f) vertex.normal = glm::normalize(normal);
					const auto tangent = linear * glm::vec3(vertex.tangent);
					if(glm::dot(tangent, tangent) > 1e-12f) vertex.tangent = glm::vec4(glm::normalize(tangent), vertex.tangent.w);
				}
				part.skin_bones.clear();
				part.skin_weights.clear();
				parts.push_back(std::move(part));
			}
		}
}

inline void validate_pdx_rig(std::string_view model, std::string_view animation, std::string_view attachment) {
	struct bone {
		std::string_view name, bind;
		uint32_t index = UINT32_MAX, parent = UINT32_MAX;
	};
	std::vector<bone> bones;
	std::string_view shape, attachment_parent, attachment_p, attachment_q;
	pdx_binary(model).read([&](auto const& path) {
		if(path.size() != 4 || path[0] != "object" || path[2] != "skeleton") return;
		if(shape.empty()) shape = path[1];
		if(path[1] == shape) bones.push_back({path[3], {}});
	}, [&](auto const& path, std::string_view key, pdx_property value) {
		if(path.size() == 4 && path[0] == "object" && path[1] == shape && path[2] == "skeleton") {
			auto& current = bones.back();
			if(key == "ix" && value.type == 'i') current.index = pdx_binary::word(value.bytes, 0);
			if(key == "pa" && value.type == 'i') current.parent = pdx_binary::word(value.bytes, 0);
			if(key == "tx" && value.type == 'f') current.bind = value.bytes;
		}
		if(path.size() == 2 && path[0] == "locator" && path[1] == attachment) {
			if(key == "pa" && value.type == 's') attachment_parent = value.bytes;
			if(key == "p" && value.type == 'f') attachment_p = value.bytes;
			if(key == "q" && value.type == 'f') attachment_q = value.bytes;
		}
	});
	if(bones.empty() || bones.size() > 1024) throw std::runtime_error("Invalid PDX rig");
	std::sort(bones.begin(), bones.end(), [](auto const& a, auto const& b) { return a.index < b.index; });
	const auto motion = read_pdx_motion(animation);
	std::vector<glm::mat4> inverse_bind(bones.size()), rest(bones.size());
	std::vector<glm::mat4> first_pose(bones.size()), later_pose(bones.size());
	std::vector<bool> bind_valid(bones.size()), pose_valid(bones.size());
	constexpr auto none = UINT32_MAX;
	unsigned matched = 0, changed = 0;
	for(size_t i = 0; i < bones.size(); ++i) {
		const auto& current = bones[i];
		if(current.index != i || current.bind.size() != 48 || (current.parent != none && current.parent >= i))
			throw std::runtime_error("Invalid PDX bind hierarchy");
		glm::mat4 inverse(1.f);
		for(unsigned col = 0; col < 4; ++col) for(unsigned row = 0; row < 3; ++row)
			inverse[col][row] = pdx_number(current.bind, col * 3 + row);
		const auto determinant = glm::determinant(inverse);
		bind_valid[i] = std::abs(determinant) >= .000001f && std::isfinite(determinant);
		if(bind_valid[i]) {
			inverse_bind[i] = inverse;
			rest[i] = glm::inverse(inverse);
		}
		const auto track = std::find_if(motion.tracks.begin(), motion.tracks.end(), [&](auto const& t) {
			return t.name == current.name;
		});
		if(current.parent != none && !pose_valid[current.parent]) continue;
		glm::mat4 first(1.f), later(1.f);
		if(track != motion.tracks.end()) {
			++matched;
			first = motion.sample(*track, 0u);
			later = motion.sample(*track, motion.frames / 2);
			if(!changed && !track->channels.empty()) {
				for(unsigned frame = 1; frame < motion.frames && !changed; ++frame) {
					const auto candidate = motion.sample(*track, frame);
					for(unsigned col = 0; col < 4; ++col)
						if(glm::dot(first[col] - candidate[col], first[col] - candidate[col]) > .0000001f) { ++changed; break; }
				}
			}
		} else {
			// A sampled local transform can still drive a helper without an invertible bind pose.
			if(!bind_valid[i] || (current.parent != none && !bind_valid[current.parent])) continue;
			first = later = (current.parent == none ? rest[i] : inverse_bind[current.parent] * rest[i]);
		}
		pose_valid[i] = true;
		first_pose[i] = current.parent == none ? first : first_pose[current.parent] * first;
		later_pose[i] = current.parent == none ? later : later_pose[current.parent] * later;
	}
	if(!matched || !changed) throw std::runtime_error("PDX animation did not drive the decoded rig");
	if(!attachment.empty()) {
		const auto name = attachment_parent.empty() ? attachment : attachment_parent;
		const auto anchor = std::find_if(bones.begin(), bones.end(), [&](auto const& b) { return b.name == name; });
		if(anchor == bones.end()) throw std::runtime_error("PDX attachment parent is unresolved");
		const auto at = size_t(anchor - bones.begin());
		if(!pose_valid[at]) throw std::runtime_error("Unresolved animated PDX attachment transform");
		const auto local = attachment_parent.empty() ? glm::mat4(1.f) : pdx_transform(attachment_p, attachment_q, {});
		for(auto const& pose : {first_pose[at], later_pose[at]}) {
			const auto world = pose * local;
			const float transform = glm::dot(world[0], world[0]) + glm::dot(world[3], world[3]);
			if(!std::isfinite(transform) || transform <= 0.f) throw std::runtime_error("Invalid PDX attachment transform");
		}
	}
}
}
}
