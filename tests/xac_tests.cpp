#include "catch.hpp"
#include "xac.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unordered_set>

TEST_CASE("XAC bind transforms include ancestors without meshes", "[gfx][xac]") {
	emfx::xac_context actor;

	// Skeleton roots commonly own no geometry.  A child mesh must still inherit
	// this translation when its bind-space vertices are baked for the map VBO.
	emfx::xac_pp_actor_node root;
	root.position = { 10.0f, 0.0f, 0.0f };
	root.rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
	root.scale = { 1.0f, 1.0f, 1.0f };
	actor.nodes.push_back(root);

	emfx::xac_pp_actor_node child;
	child.parent_id = 0;
	child.position = { 0.0f, 5.0f, 0.0f };
	child.rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
	child.scale = { 1.0f, 1.0f, 1.0f };
	emfx::xac_pp_actor_mesh mesh;
	mesh.vertices.push_back({ 1.0f, 0.0f, 0.0f });
	child.meshes.push_back(mesh);
	actor.nodes.push_back(child);

	emfx::finish(actor);
	auto const& position = actor.nodes[1].meshes[0].vertices[0];
	CAPTURE(position.x, position.y, position.z);
	REQUIRE(position.x == Approx(11.0f));
	// XAC's map coordinate conversion keeps the loader's established inverted
	// Y convention; this assertion checks the inherited transform, not that
	// convention itself.
	REQUIRE(position.y == Approx(-5.0f));
	REQUIRE(position.z == Approx(0.0f));
}

TEST_CASE("Victoria II infantry clips match their XAC skeleton", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the real-asset XAC/XSM compatibility check");
		return;
	}

	auto load_binary = [](std::string const& path) {
		std::ifstream input(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	};
	auto const root = std::string(game_root) + "/gfx/anims/";
	auto actor_data = load_binary(root + "generic_euro_infantry.xac");
	REQUIRE_FALSE(actor_data.empty());

	parsers::error_handler actor_errors("generic_euro_infantry.xac");
	emfx::xac_context actor;
	emfx::parse_xac(actor, actor_data.data(), actor_data.data() + actor_data.size(), actor_errors);
	INFO(actor_errors.accumulated_errors);
	REQUIRE(actor_errors.accumulated_errors.empty());
	REQUIRE_FALSE(actor.nodes.empty());
	if(std::getenv("ALICE_DUMP_XSM_TRACKS")) {
		for(size_t node_index = 0; node_index < actor.nodes.size(); ++node_index) {
			auto const& node = actor.nodes[node_index];
			std::cout << "ALICE-XAC-NODE " << node_index << " parent=" << node.parent_id
				<< " name=" << node.name
				<< " p=(" << node.position.x << ',' << node.position.y << ',' << node.position.z << ')'
				<< " q=(" << node.rotation.x << ',' << node.rotation.y << ',' << node.rotation.z << ',' << node.rotation.w << ')' << '\n';
		}
	}
	uint32_t influence_count = 0;
	for(auto const& node : actor.nodes) {
		for(auto const& mesh : node.meshes) {
			REQUIRE(mesh.influence_starts.size() == mesh.influence_counts.size());
			for(auto const& influence : mesh.influences) {
				REQUIRE(influence.bone_id >= 0);
				REQUIRE(size_t(influence.bone_id) < actor.nodes.size());
				++influence_count;
			}
			for(size_t range = 0; range < mesh.influence_starts.size(); ++range)
				REQUIRE(size_t(mesh.influence_starts[range]) + size_t(mesh.influence_counts[range]) <= mesh.influences.size());
		}
	}
	REQUIRE(influence_count > 0);

	// This is the CPU reference for the runtime `bind` diagnostic mode.  The
	// skinned VBO is in this same static bind space, so an unsampled palette
	// must be exactly identity for every real infantry bone.
	std::vector<emfx::xac_mat4x4> bind_palette;
	emfx::compose_xsm_skinning_palette(actor, {}, bind_palette);
	REQUIRE(bind_palette.size() == actor.nodes.size());
	for(auto const& matrix : bind_palette)
		for(size_t column = 0; column < 4; ++column)
			for(size_t row = 0; row < 4; ++row)
				REQUIRE(matrix.m[column * 4 + row] == Approx(column == row ? 1.f : 0.f).margin(0.0001f));

	std::unordered_set<std::string> skeleton_names;
	for(auto const& node : actor.nodes)
		skeleton_names.insert(node.name);
	// `avatars.gfx` selects idle_3 for the standard infantry actors.  Keep the
	// two other shipped idle variations in the compatibility scan as well so a
	// future state-selection implementation can use only verified originals.
	for(auto const& clip_name : { "infantry_idle_1.xsm", "infantry_idle_2.xsm", "infantry_idle_3.xsm", "infantry_moving.xsm", "infantry_attack.xsm" }) {
		auto motion_data = load_binary(root + clip_name);
		INFO(clip_name);
		REQUIRE_FALSE(motion_data.empty());

		parsers::error_handler motion_errors(clip_name);
		emfx::xsm_context motion;
		REQUIRE(emfx::parse_xsm(motion, motion_data.data(), motion_data.data() + motion_data.size(), motion_errors));
		REQUIRE(motion_errors.accumulated_errors.empty());
		REQUIRE_FALSE(motion.submotions.empty());
		// Opt-in, real-asset probe used to diagnose animation data without
		// changing the renderer.  It deliberately exposes pose, bind, and the
		// first keyed values together so an XSM convention mismatch can be
		// established from the asset rather than guessed from a rendered frame.
		if(std::getenv("ALICE_DUMP_XSM_TRACKS")) {
			std::cout << "ALICE-XSM " << clip_name << " fps=" << motion.fps << " duration=" << motion.duration << '\n';
			for(size_t track_index = 0; track_index < std::min<size_t>(motion.submotions.size(), 16); ++track_index) {
				auto const& track = motion.submotions[track_index];
				std::cout << "ALICE-XSM-TRACK " << track.node_name
					<< " pose-p=(" << track.pose_position.x << ',' << track.pose_position.y << ',' << track.pose_position.z << ')'
					<< " bind-p=(" << track.bind_position.x << ',' << track.bind_position.y << ',' << track.bind_position.z << ')'
					<< " pose-q=(" << track.pose_rotation.x << ',' << track.pose_rotation.y << ',' << track.pose_rotation.z << ',' << track.pose_rotation.w << ')'
					<< " bind-q=(" << track.bind_rotation.x << ',' << track.bind_rotation.y << ',' << track.bind_rotation.z << ',' << track.bind_rotation.w << ')';
				if(!track.position_keys.empty()) {
					auto const& key = track.position_keys.front();
					std::cout << " key-p@" << key.time << "=(" << key.value.x << ',' << key.value.y << ',' << key.value.z << ')';
				}
				if(!track.rotation_keys.empty()) {
					auto const& key = track.rotation_keys.front();
					std::cout << " key-q@" << key.time << "=(" << key.value.x << ',' << key.value.y << ',' << key.value.z << ',' << key.value.w << ')';
				}
				std::cout << '\n';
			}
		}

		uint32_t matching_tracks = 0;
		uint32_t scale_key_count = 0;
		uint32_t scale_rotation_key_count = 0;
		for(auto const& track : motion.submotions) {
			matching_tracks += skeleton_names.contains(track.node_name) ? 1u : 0u;
			scale_key_count += uint32_t(track.scale_keys.size());
			scale_rotation_key_count += uint32_t(track.scale_rotation_keys.size());
		}
		REQUIRE(matching_tracks > 0);
		// The parser must retain every serialized channel.  Whether a particular
		// clip elects to key scale is an asset choice, not a reason to discard it.
		INFO("scale keys=" << scale_key_count << ", scale-rotation keys=" << scale_rotation_key_count);

		std::vector<emfx::xsm_sampled_submotion> sampled;
		std::vector<emfx::xac_mat4x4> palette;
		emfx::sample_xsm_pose(motion, motion.duration * 0.5f, sampled);
		for(auto const& pose : sampled) {
			REQUIRE(std::isfinite(pose.scale.x));
			REQUIRE(std::isfinite(pose.scale.y));
			REQUIRE(std::isfinite(pose.scale.z));
			REQUIRE(std::isfinite(pose.scale_rotation.x));
			REQUIRE(std::isfinite(pose.scale_rotation.y));
			REQUIRE(std::isfinite(pose.scale_rotation.z));
			REQUIRE(std::isfinite(pose.scale_rotation.w));
		}
		emfx::compose_xsm_skinning_palette(actor, sampled, palette);
		REQUIRE(palette.size() == actor.nodes.size());
		for(auto const& matrix : palette)
			for(float value : matrix.m)
				REQUIRE(std::isfinite(value));
	}
}

TEST_CASE("Victoria II country infantry actors retain their authored diffuse assets", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the original country-actor asset check");
		return;
	}

	auto load_binary = [](std::string const& path) {
		std::ifstream input(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	};
	auto const root = std::string(game_root) + "/gfx/anims/";
	// These are the original actor files selected by graphical cultures in the
	// shipped countries and avatars definitions.  The renderer must use their
	// XAC material stem verbatim plus `.dds`, rather than manufacture a generic
	// `...Diffuse.dds` name.
	for(auto const& actor_name : std::array{
			"french_infantry.xac", "british_infantry.xac", "Prussian_Infantry.xac", "russian_infantry.xac",
			"Spanish_Infantry.xac", "Generic_Arab_Infantry.xac", "Generic_SA_Infantry.xac", "Generic_African_Infantry.xac" }) {
		auto actor_data = load_binary(root + actor_name);
		INFO(actor_name);
		REQUIRE_FALSE(actor_data.empty());
		parsers::error_handler actor_errors(actor_name);
		emfx::xac_context actor;
		emfx::parse_xac(actor, actor_data.data(), actor_data.data() + actor_data.size(), actor_errors);
		REQUIRE(actor_errors.accumulated_errors.empty());
		REQUIRE_FALSE(actor.nodes.empty());

		bool found_authored_diffuse = false;
		for(auto const& material : actor.materials) {
			for(auto const& layer : material.layers) {
				if(layer.map_type != emfx::xac_pp_material_map_type::diffuse || layer.texture.empty()) continue;
				std::ifstream diffuse(root + layer.texture + ".dds", std::ios::binary);
				if(diffuse) found_authored_diffuse = true;
			}
		}
		REQUIRE(found_authored_diffuse);

		auto idle_data = load_binary(root + "infantry_idle_3.xsm");
		REQUIRE_FALSE(idle_data.empty());
		parsers::error_handler motion_errors("infantry_idle_3.xsm");
		emfx::xsm_context idle;
		REQUIRE(emfx::parse_xsm(idle, idle_data.data(), idle_data.data() + idle_data.size(), motion_errors));
		REQUIRE(motion_errors.accumulated_errors.empty());
		std::unordered_set<std::string> skeleton_names;
		for(auto const& node : actor.nodes) skeleton_names.insert(node.name);
		uint32_t matching_tracks = 0;
		for(auto const& track : idle.submotions) matching_tracks += skeleton_names.contains(track.node_name) ? 1u : 0u;
		REQUIRE(matching_tracks > 0);
	}
}

TEST_CASE("Victoria II European infantry actors use compatible original animation clips", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to validate the shipped European actor/XSM combinations");
		return;
	}
	auto load_binary = [](std::string const& path) {
		std::ifstream input(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	};
	auto const anim_root = std::string(game_root) + "/gfx/anims/";
	// The original root shadow is an actor in its own right. Parse it once and
	// use its true node count below so the test covers the same attachment
	// palette that the map renderer submits, rather than an invented quad.
	auto shadow_data = load_binary(anim_root + "Infantry_shadowblob.xac");
	REQUIRE_FALSE(shadow_data.empty());
	parsers::error_handler shadow_errors("Infantry_shadowblob.xac");
	emfx::xac_context shadow;
	emfx::parse_xac(shadow, shadow_data.data(), shadow_data.data() + shadow_data.size(), shadow_errors);
	REQUIRE(shadow_errors.accumulated_errors.empty());
	REQUIRE_FALSE(shadow.nodes.empty());
	uint32_t shadow_triangle_indices = 0;
	for(auto const& node : shadow.nodes)
		for(auto const& mesh : node.meshes)
			for(auto const& submesh : mesh.submeshes)
				shadow_triangle_indices += uint32_t(submesh.indices.size());
	REQUIRE(shadow_triangle_indices >= 3);
	std::ifstream avatars_file(std::string(game_root) + "/interface/avatars.gfx", std::ios::binary);
	REQUIRE(avatars_file.good());
	std::string const avatars((std::istreambuf_iterator<char>(avatars_file)), std::istreambuf_iterator<char>());
	struct european_actor {
		char const* definition_name;
		char const* xac_file;
	};
	// These are the concrete 1836 European graphical-culture actors. Keeping
	// this table sourced from avatars.gfx's declarations gives the map renderer
	// regression coverage for the actual national assets, not just its generic
	// fallback model.
	for(auto const& expected : std::array<european_actor, 8>{ {
		{ "FrenchGCInfantry", "french_infantry.xac" },
		{ "PrussianGCInfantry", "Prussian_Infantry.xac" },
		{ "BritishGCInfantry", "british_infantry.xac" },
		{ "RussianGCInfantry", "russian_infantry.xac" },
		{ "SpanishGCInfantry", "Spanish_Infantry.xac" },
		{ "MiddleEasternGCInfantry", "Generic_Arab_Infantry.xac" },
		{ "SouthAmericanGCInfantry", "Generic_SA_Infantry.xac" },
		{ "AfricanGCInfantry2", "Generic_African_Infantry.xac" },
	} }) {
		INFO(expected.definition_name);
		auto const definition_begin = avatars.find("name = \"" + std::string(expected.definition_name) + "\"");
		REQUIRE(definition_begin != std::string::npos);
		auto const definition_end = avatars.find("EMFXActorType", definition_begin + 1);
		auto const definition = avatars.substr(definition_begin,
			definition_end == std::string::npos ? std::string::npos : definition_end - definition_begin);
		REQUIRE(definition.find("name = \"InfantryShadowblob\"") != std::string::npos);
		REQUIRE(definition.find("node = \"Root\"") != std::string::npos);
		auto actor_data = load_binary(anim_root + expected.xac_file);
		REQUIRE_FALSE(actor_data.empty());
		parsers::error_handler actor_errors(expected.xac_file);
		emfx::xac_context actor;
		emfx::parse_xac(actor, actor_data.data(), actor_data.data() + actor_data.size(), actor_errors);
		REQUIRE(actor_errors.accumulated_errors.empty());
		REQUIRE_FALSE(actor.nodes.empty());

		// Every limb bone must lie inside the geometry it drives.  Reading the
		// serialized quaternions w-first put knees, elbows and hands more than
		// two units away from their vertices while all finiteness and identity
		// checks still passed.  Authored geometry is also Y-up and above ground.
		std::vector<emfx::xac_mat4x4> bind_globals;
		emfx::compose_xsm_global_pose(actor, {}, bind_globals);
		for(auto const bone_name : { "Left_Knee", "Right_Knee", "Left_Foot", "Right_Foot", "Left_Elbow", "Right_Elbow", "GunNode", "Right_Hand" }) {
			INFO(bone_name);
			float nearest = 1000.f;
			for(size_t bone = 0; bone < actor.nodes.size(); ++bone) {
				if(actor.nodes[bone].name != bone_name) continue;
				auto const& g = bind_globals[bone].m;
				for(auto const& node : actor.nodes) for(auto const& mesh : node.meshes) {
					for(size_t vi = 0; vi < mesh.vertices.size(); ++vi) {
						auto const skin = emfx::extract_xac_vertex_skinning(mesh, vi, actor.nodes.size());
						if(skin.bone_ids[0] != bone || skin.weights.x < 0.5f) continue;
						auto const& v = mesh.vertices[vi];
						REQUIRE(v.y > 0.f);
						nearest = std::min(nearest, std::sqrt((v.x - g[12]) * (v.x - g[12])
							+ (v.y - g[13]) * (v.y - g[13]) + (v.z - g[14]) * (v.z - g[14])));
					}
				}
			}
			REQUIRE(nearest < 0.6f);
		}

		std::unordered_set<std::string> skeleton_nodes;
		for(auto const& node : actor.nodes) skeleton_nodes.insert(node.name);
		// The actor's unanimated bind pose is the renderer's invariant: its
		// palette must remain identity because VBO vertices have already been
		// baked into that exact pose by finish().
		std::vector<emfx::xac_mat4x4> bind_palette;
		emfx::compose_xsm_skinning_palette(actor, {}, bind_palette);
		REQUIRE(bind_palette.size() == actor.nodes.size());
		for(auto const& matrix : bind_palette)
			for(size_t column = 0; column < 4; ++column)
				for(size_t row = 0; row < 4; ++row)
					REQUIRE(matrix.m[column * 4 + row] == Approx(column == row ? 1.f : 0.f).margin(0.0001f));

		for(auto const& clip_file : { "infantry_idle_3.xsm", "infantry_moving.xsm", "infantry_attack.xsm" }) {
			auto clip_data = load_binary(anim_root + clip_file);
			INFO(clip_file);
			REQUIRE_FALSE(clip_data.empty());
			parsers::error_handler clip_errors(clip_file);
			emfx::xsm_context clip;
			REQUIRE(emfx::parse_xsm(clip, clip_data.data(), clip_data.data() + clip_data.size(), clip_errors));
			REQUIRE(clip_errors.accumulated_errors.empty());
			uint32_t matching_tracks = 0;
			for(auto const& track : clip.submotions)
				matching_tracks += skeleton_nodes.contains(track.node_name) ? 1u : 0u;
			REQUIRE(matching_tracks > 0);

			std::vector<emfx::xsm_sampled_submotion> sampled;
			emfx::sample_xsm_pose(clip, clip.duration * 0.5f, sampled);
			std::vector<emfx::xac_mat4x4> palette;
			emfx::compose_xsm_skinning_palette(actor, sampled, palette);
			REQUIRE(palette.size() == actor.nodes.size());
			for(auto const& matrix : palette)
				for(float value : matrix.m)
					REQUIRE(std::isfinite(value));
			std::vector<emfx::xac_mat4x4> shadow_palette;
			REQUIRE(emfx::compose_xsm_attachment_palette(actor, palette, "Root", shadow.nodes.size(), shadow_palette));
			REQUIRE(shadow_palette.size() == shadow.nodes.size());
			for(auto const& matrix : shadow_palette)
				for(float value : matrix.m)
					REQUIRE(std::isfinite(value));
		}
	}
}

TEST_CASE("Victoria II French infantry retains its authored shadow attachment contract", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the original avatar attachment check");
		return;
	}

	// The original actor does not own a fabricated drop shadow: avatars.gfx
	// declares a distinct actor that is attached at the infantry Root node. Keep
	// this relationship visible to regression coverage so map rendering cannot
	// silently substitute the legacy generic shadow while resolving FrenchGC.
	std::ifstream input(std::string(game_root) + "/interface/avatars.gfx", std::ios::binary);
	REQUIRE(input.good());
	std::string const avatars((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	auto const french = avatars.find("name = \"FrenchGCInfantry\"");
	REQUIRE(french != std::string::npos);
	auto const french_end = avatars.find("EMFXActorType", french + 1);
	auto const french_definition = avatars.substr(french, french_end == std::string::npos ? std::string::npos : french_end - french);
	REQUIRE(french_definition.find("actorfile = \"gfx\\anims\\french_infantry.xac\"") != std::string::npos);
	REQUIRE(french_definition.find("name = \"InfantryShadowblob\"") != std::string::npos);
	REQUIRE(french_definition.find("node = \"Root\"") != std::string::npos);

	// The attachment must also resolve to a shipped actor resource, rather than
	// merely appearing as an unbound symbolic name in the definition.
	// The first textual matches are attachment references. Find the matching
	// EMFXActorType block which actually owns an actorfile, tolerating the
	// whitespace/newline layout used by the shipped definitions.
	std::string shadow_definition;
	for(auto shadow = avatars.find("name = \"InfantryShadowblob\""); shadow != std::string::npos;
		shadow = avatars.find("name = \"InfantryShadowblob\"", shadow + 1)) {
		auto const shadow_end = avatars.find("EMFXActorType", shadow + 1);
		auto const candidate = avatars.substr(shadow, shadow_end == std::string::npos ? std::string::npos : shadow_end - shadow);
		if(candidate.find("actorfile") != std::string::npos) {
			shadow_definition = candidate;
			break;
		}
	}
	REQUIRE_FALSE(shadow_definition.empty());
	auto const actorfile_key = shadow_definition.find("actorfile");
	REQUIRE(actorfile_key != std::string::npos);
	auto const quote_begin = shadow_definition.find('"', actorfile_key);
	REQUIRE(quote_begin != std::string::npos);
	auto const file_begin = quote_begin + 1;
	auto const file_end = shadow_definition.find('"', file_begin);
	REQUIRE(file_end != std::string::npos);
	auto const relative_file = shadow_definition.substr(file_begin, file_end - file_begin);
	std::ifstream shadow_xac(std::string(game_root) + "/" + relative_file, std::ios::binary);
	REQUIRE(shadow_xac.good());
}

TEST_CASE("Victoria II Zulu spear attachment follows the authored Right_Hand node", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the original Zulu attachment check");
		return;
	}
	auto load_binary = [](std::string const& path) {
		std::ifstream input(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	};
	auto parse_actor = [&](char const* name, emfx::xac_context& actor) {
		auto bytes = load_binary(std::string(game_root) + "/gfx/anims/" + name);
		INFO(name);
		REQUIRE_FALSE(bytes.empty());
		parsers::error_handler errors(name);
		emfx::parse_xac(actor, bytes.data(), bytes.data() + bytes.size(), errors);
		INFO(errors.accumulated_errors);
		REQUIRE(errors.accumulated_errors.empty());
		REQUIRE_FALSE(actor.nodes.empty());
	};
	emfx::xac_context zulu;
	emfx::xac_context spear;
	parse_actor("Zulu_Infantry.xac", zulu);
	parse_actor("Zulu_Spear.xac", spear);
	auto const right_hand = std::find_if(zulu.nodes.begin(), zulu.nodes.end(), [](auto const& node) {
		return node.name == "Right_Hand";
	});
	REQUIRE(right_hand != zulu.nodes.end());
	REQUIRE_FALSE(spear.nodes.empty());

	// First prove the source definition, not a hand-maintained mapping, selects
	// this exact independently-authored XAC at this exact node.
	std::ifstream avatars_file(std::string(game_root) + "/interface/avatars.gfx", std::ios::binary);
	REQUIRE(avatars_file.good());
	std::string const avatars((std::istreambuf_iterator<char>(avatars_file)), std::istreambuf_iterator<char>());
	auto const zulu_definition_start = avatars.find("name = \"ZuluGCInfantry\"");
	REQUIRE(zulu_definition_start != std::string::npos);
	auto const zulu_definition_end = avatars.find("EMFXActorType", zulu_definition_start + 1);
	auto const zulu_definition = avatars.substr(zulu_definition_start,
		zulu_definition_end == std::string::npos ? std::string::npos : zulu_definition_end - zulu_definition_start);
	REQUIRE(zulu_definition.find("name = \"ZuluGCSpear\"") != std::string::npos);
	REQUIRE(zulu_definition.find("node = \"Right_Hand\"") != std::string::npos);

	for(auto const& clip_name : { "Zulu_Idle.xsm", "Zulu_Moving.xsm", "Zulu_Attack.xsm" }) {
		auto bytes = load_binary(std::string(game_root) + "/gfx/anims/" + clip_name);
		INFO(clip_name);
		REQUIRE_FALSE(bytes.empty());
		parsers::error_handler errors(clip_name);
		emfx::xsm_context clip;
		REQUIRE(emfx::parse_xsm(clip, bytes.data(), bytes.data() + bytes.size(), errors));
		REQUIRE(errors.accumulated_errors.empty());
		std::vector<emfx::xsm_sampled_submotion> sampled;
		emfx::sample_xsm_pose(clip, clip.duration * 0.5f, sampled);
		std::vector<emfx::xac_mat4x4> parent_palette;
		emfx::compose_xsm_skinning_palette(zulu, sampled, parent_palette);
		std::vector<emfx::xac_mat4x4> attachment_palette;
		REQUIRE(emfx::compose_xsm_attachment_palette(zulu, parent_palette, "Right_Hand", spear.nodes.size(), attachment_palette));
		REQUIRE(attachment_palette.size() == spear.nodes.size());
		for(auto const& matrix : attachment_palette)
			for(float value : matrix.m)
				REQUIRE(std::isfinite(value));
	}
}

TEST_CASE("XSM pose sampling interpolates tracks and normalizes rotations", "[gfx][xac]") {
	emfx::xsm_context motion;
	motion.duration = 2.0f;
	emfx::xsm_submotion track;
	track.node_name = "arm";
	track.pose_position = { 9.0f, 9.0f, 9.0f };
	track.pose_rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
	track.position_keys = { { { 0.0f, 0.0f, 0.0f }, 0.0f }, { { 4.0f, 2.0f, -2.0f }, 1.0f } };
	track.rotation_keys = { { { 0.0f, 0.0f, 0.0f, 1.0f }, 0.0f }, { { 0.0f, 0.0f, 2.0f, 0.0f }, 1.0f } };
	track.pose_scale = { 1.0f, 1.0f, 1.0f };
	track.pose_scale_rotation = { 0.0f, 0.0f, 0.0f, 1.0f };
	track.scale_keys = { { { 1.0f, 1.0f, 1.0f }, 0.0f }, { { 3.0f, 5.0f, 7.0f }, 1.0f } };
	track.scale_rotation_keys = { { { 0.0f, 0.0f, 0.0f, 1.0f }, 0.0f }, { { 0.0f, 0.0f, 2.0f, 0.0f }, 1.0f } };
	motion.submotions.push_back(track);

	std::vector<emfx::xsm_sampled_submotion> sampled;
	emfx::sample_xsm_pose(motion, 0.5f, sampled);
	REQUIRE(sampled.size() == size_t(1));
	REQUIRE(sampled[0].node_name == "arm");
	REQUIRE(sampled[0].position.x == Approx(2.0f));
	REQUIRE(sampled[0].position.y == Approx(1.0f));
	REQUIRE(sampled[0].position.z == Approx(-1.0f));
	REQUIRE(sampled[0].scale.x == Approx(2.0f));
	REQUIRE(sampled[0].scale.y == Approx(3.0f));
	REQUIRE(sampled[0].scale.z == Approx(4.0f));
	float const length = std::sqrt(sampled[0].rotation.x * sampled[0].rotation.x + sampled[0].rotation.y * sampled[0].rotation.y + sampled[0].rotation.z * sampled[0].rotation.z + sampled[0].rotation.w * sampled[0].rotation.w);
	REQUIRE(length == Approx(1.0f));
	float const scale_rotation_length = std::sqrt(sampled[0].scale_rotation.x * sampled[0].scale_rotation.x + sampled[0].scale_rotation.y * sampled[0].scale_rotation.y + sampled[0].scale_rotation.z * sampled[0].scale_rotation.z + sampled[0].scale_rotation.w * sampled[0].scale_rotation.w);
	REQUIRE(scale_rotation_length == Approx(1.0f));

	// The clip loops at its documented duration.
	emfx::sample_xsm_pose(motion, 2.5f, sampled);
	REQUIRE(sampled[0].position.x == Approx(2.0f));
}

TEST_CASE("XSM pose composition inherits animated parent transforms", "[gfx][xac]") {
	emfx::xac_context actor;
	emfx::xac_pp_actor_node root;
	root.name = "root";
	root.position = { 1.f, 0.f, 0.f };
	// XAC/XSM store quaternions as (x, y, z, w), so this is identity.
	root.rotation = { 0.f, 0.f, 0.f, 1.f };
	root.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(root);
	emfx::xac_pp_actor_node child;
	child.name = "child";
	child.parent_id = 0;
	child.position = { 0.f, 2.f, 0.f };
	child.rotation = { 0.f, 0.f, 0.f, 1.f };
	child.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(child);

	std::vector<emfx::xsm_sampled_submotion> sampled = { { "root", { 10.f, 0.f, 0.f }, { 0.f, 0.f, 0.f, 1.f } } };
	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_global_pose(actor, sampled, palette);
	REQUIRE(palette.size() == size_t(2));
	REQUIRE(palette[0].m[12] == Approx(10.f));
	REQUIRE(palette[1].m[12] == Approx(10.f));
	// Identity parent rotation: the child keeps its authored +Y offset.
	REQUIRE(palette[1].m[13] == Approx(2.f));
}

TEST_CASE("XSM hierarchy applies xyzw parent rotations to child offsets", "[gfx][xac]") {
	// +90 degrees about X in (x,y,z,w) order must carry the child's +Y to +Z.
	// Translations alone cannot reveal a reversed product or component order.
	emfx::xac_context actor;
	emfx::xac_pp_actor_node root;
	root.name = "root";
	root.position = { 2.f, -1.f, 0.f };
	root.rotation = { 0.70710678f, 0.f, 0.f, 0.70710678f };
	root.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(root);
	emfx::xac_pp_actor_node child;
	child.name = "child";
	child.parent_id = 0;
	child.position = { 0.f, 3.f, 0.f };
	child.rotation = { 0.f, 0.f, 0.f, 1.f };
	child.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(child);

	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_global_pose(actor, {}, palette);
	REQUIRE(palette.size() == size_t(2));
	REQUIRE(palette[1].m[12] == Approx(2.f));
	REQUIRE(palette[1].m[13] == Approx(-1.f));
	REQUIRE(palette[1].m[14] == Approx(3.f).margin(0.0001f));
}

TEST_CASE("XAC map-space conversion commutes with skinning", "[gfx][xac]") {
	emfx::xac_mat4x4 m{};
	// 90 degrees about X plus a translation, column-major.
	m.m[0] = 1.f; m.m[6] = 1.f; m.m[9] = -1.f; m.m[15] = 1.f;
	m.m[12] = 2.f; m.m[13] = -3.f; m.m[14] = 4.f;
	auto apply = [](emfx::xac_mat4x4 const& a, emfx::xac_vector3f v) {
		return emfx::xac_vector3f{
			a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12],
			a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13],
			a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] };
	};
	std::vector<emfx::xac_mat4x4> converted;
	emfx::xac_skinning_to_map_space({ m }, 1.5f, converted);
	emfx::xac_vector3f const v{ 1.f, 5.f, -2.f };
	auto const expected = emfx::xac_point_to_map_space(apply(m, v), 1.5f);
	auto const actual = apply(converted[0], emfx::xac_point_to_map_space(v, 1.5f));
	REQUIRE(actual.x == Approx(expected.x));
	REQUIRE(actual.y == Approx(expected.y));
	REQUIRE(actual.z == Approx(expected.z));
}

TEST_CASE("XSM skinning palette removes the bind pose", "[gfx][xac]") {
	emfx::xac_context actor;
	emfx::xac_pp_actor_node root;
	root.name = "root";
	root.position = { 1.f, 0.f, 0.f };
	// XAC/XSM store quaternions as (x, y, z, w), so this is identity.
	root.rotation = { 0.f, 0.f, 0.f, 1.f };
	root.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(root);
	emfx::xac_pp_actor_node child;
	child.name = "child";
	child.parent_id = 0;
	child.position = { 0.f, 2.f, 0.f };
	child.rotation = { 0.f, 0.f, 0.f, 1.f };
	child.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(child);

	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_skinning_palette(actor, {}, palette);
	REQUIRE(palette.size() == size_t(2));
	REQUIRE(palette[0].m[0] == Approx(1.f));
	REQUIRE(palette[0].m[12] == Approx(0.f));
	REQUIRE(palette[1].m[13] == Approx(0.f));

	std::vector<emfx::xsm_sampled_submotion> sampled = { { "root", { 10.f, 0.f, 0.f }, { 0.f, 0.f, 0.f, 1.f } } };
	emfx::compose_xsm_skinning_palette(actor, sampled, palette);
	REQUIRE(palette[0].m[12] == Approx(9.f));
	REQUIRE(palette[1].m[12] == Approx(9.f));
	REQUIRE(palette[1].m[13] == Approx(0.f));
}

TEST_CASE("XSM retarget palette removes a differing clip bind pose", "[gfx][xac]") {
	emfx::xac_context actor;
	emfx::xac_pp_actor_node root;
	root.name = "root";
	root.position = { 10.f, 0.f, 0.f };
	root.rotation = { 0.f, 0.f, 0.f, 1.f };
	root.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(root);

	emfx::xsm_context motion;
	emfx::xsm_submotion track;
	track.node_name = "root";
	track.bind_position = { 2.f, 0.f, 0.f };
	track.bind_rotation = { 0.f, 0.f, 0.f, 1.f };
	track.bind_scale = { 1.f, 1.f, 1.f };
	track.bind_scale_rotation = { 0.f, 0.f, 0.f, 1.f };
	motion.submotions.push_back(track);

	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_retargeted_skinning_palette(actor, motion,
		{ { "root", track.bind_position, track.bind_rotation } }, palette);
	REQUIRE(palette.size() == size_t(1));
	for(size_t column = 0; column < 4; ++column)
		for(size_t row = 0; row < 4; ++row)
			REQUIRE(palette[0].m[column * 4 + row] == Approx(column == row ? 1.f : 0.f).margin(0.0001f));

	emfx::compose_xsm_retargeted_skinning_palette(actor, motion,
		{ { "root", { 3.f, 0.f, 0.f }, track.bind_rotation } }, palette);
	REQUIRE(palette[0].m[12] == Approx(1.f));
}

TEST_CASE("XSM sampled rotations retain the XAC component order", "[gfx][xac]") {
	// XAC and Victoria II's XSM v1 both serialize the quaternion components in
	// the same order.  A matching sampled local transform must therefore leave
	// the skin matrix at identity.  This catches an accidental second component
	// remap between the XSM parser and the XAC-to-GLSL matrix conversion.
	emfx::xac_context actor;
	emfx::xac_pp_actor_node node;
	node.name = "Hip";
	node.position = { 1.f, 2.f, 3.f };
	node.rotation = { 0.492446f, 0.507441f, 0.492446f, 0.507441f };
	node.scale = { 1.f, 1.f, 1.f };
	actor.nodes.push_back(node);

	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_skinning_palette(actor, { { "Hip", node.position, node.rotation } }, palette);
	REQUIRE(palette.size() == size_t(1));
	for(size_t column = 0; column < 4; ++column)
		for(size_t row = 0; row < 4; ++row)
			REQUIRE(palette[0].m[column * 4 + row] == Approx(column == row ? 1.f : 0.f).margin(0.0001f));
}

TEST_CASE("XSM skinning palette contains singular bind transforms", "[gfx][xac]") {
	emfx::xac_context actor;
	emfx::xac_pp_actor_node broken;
	broken.name = "collapsed";
	broken.position = { 3.f, 4.f, 5.f };
	broken.rotation = { 1.f, 0.f, 0.f, 0.f };
	broken.scale = { 1.f, 0.f, 1.f };
	actor.nodes.push_back(broken);

	std::vector<emfx::xac_mat4x4> palette;
	emfx::compose_xsm_skinning_palette(actor, {}, palette);
	REQUIRE(palette.size() == size_t(1));
	for(int column = 0; column < 4; ++column)
		for(int row = 0; row < 4; ++row)
			REQUIRE(palette[0].m[column * 4 + row] == Approx(column == row ? 1.f : 0.f));
}

TEST_CASE("XAC vertex skinning keeps four strongest valid influences", "[gfx][xac]") {
	emfx::xac_pp_actor_mesh mesh;
	mesh.influence_starts = { 0 };
	mesh.influence_counts = { 6 };
	mesh.influences = {
		{ 0.10f, 1 }, { 0.90f, 2 }, { 0.40f, 3 },
		{ 0.80f, 4 }, { 0.70f, 5 }, { 4.00f, 99 },
	};
	auto const packed = emfx::extract_xac_vertex_skinning(mesh, 0, 6);
	REQUIRE(packed.bone_ids[0] == 2u);
	REQUIRE(packed.bone_ids[1] == 4u);
	REQUIRE(packed.bone_ids[2] == 5u);
	REQUIRE(packed.bone_ids[3] == 3u);
	REQUIRE(packed.weights.x == Approx(0.90f / 2.80f));
	REQUIRE(packed.weights.y == Approx(0.80f / 2.80f));
	REQUIRE(packed.weights.z == Approx(0.70f / 2.80f));
	REQUIRE(packed.weights.w == Approx(0.40f / 2.80f));
	REQUIRE(emfx::extract_xac_vertex_skinning(mesh, 1, 6).weights.x == Approx(1.f));
}

TEST_CASE("XAC vertex skinning follows the influence range attribute", "[gfx][xac]") {
	emfx::xac_pp_actor_mesh mesh;
	mesh.influences = { { 1.f, 2 }, { 1.f, 5 } };
	mesh.influence_starts = { 0, 1 };
	mesh.influence_counts = { 1, 1 };
	// Three vertices share two ranges, in an order unrelated to vertex number.
	mesh.influence_indices = { 1, 1, 0 };
	REQUIRE(emfx::extract_xac_vertex_skinning(mesh, 0, 6).bone_ids[0] == 5u);
	REQUIRE(emfx::extract_xac_vertex_skinning(mesh, 1, 6).bone_ids[0] == 5u);
	REQUIRE(emfx::extract_xac_vertex_skinning(mesh, 2, 6).bone_ids[0] == 2u);
}

TEST_CASE("XAC rigid vertices inherit their owning node", "[gfx][xac]") {
	emfx::xac_pp_actor_mesh mesh;
	// Rigid attachments commonly contain no per-vertex influences.  They must
	// follow the XAC node that owns their mesh rather than being assigned to the
	// root bone, which otherwise separates rifles and equipment during motion.
	auto const packed = emfx::extract_xac_vertex_skinning(mesh, 0, 6, 4);
	REQUIRE(packed.bone_ids[0] == 4u);
	REQUIRE(packed.weights.x == Approx(1.f));
}

TEST_CASE("Victoria II cavalry mount carries an unscaled saddle", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the original mount check");
		return;
	}
	auto load_binary = [](std::string const& path) {
		std::ifstream input(path, std::ios::binary);
		return std::vector<char>(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	};
	auto const root = std::string(game_root) + "/gfx/anims/";
	auto horse_data = load_binary(root + "Horse.xac");
	REQUIRE_FALSE(horse_data.empty());
	parsers::error_handler err("Horse.xac");
	emfx::xac_context horse;
	emfx::parse_xac(horse, horse_data.data(), horse_data.data() + horse_data.size(), err);
	REQUIRE(err.accumulated_errors.empty());
	REQUIRE(horse.nodes.size() <= size_t(64));
	for(auto const clip_name : { "Horse_Idle.xsm", "Horse_Moving.xsm" }) {
		INFO(clip_name);
		auto clip_data = load_binary(root + clip_name);
		REQUIRE_FALSE(clip_data.empty());
		emfx::xsm_context clip;
		REQUIRE(emfx::parse_xsm(clip, clip_data.data(), clip_data.data() + clip_data.size(), err));
		std::vector<emfx::xsm_sampled_submotion> pose;
		std::vector<emfx::xac_mat4x4> palette, saddle;
		emfx::sample_xsm_pose(clip, clip.duration * 0.3f, pose);
		emfx::compose_xsm_skinning_palette(horse, pose, palette);
		REQUIRE(emfx::compose_xsm_attachment_palette(horse, palette, "Saddle_Node", 1, saddle));
		// The 0.4 skeleton root and 2.5 saddle scales cancel; the seat is on the back.
		REQUIRE(saddle[0].m[0] == Approx(1.f).margin(0.05f));
		REQUIRE(saddle[0].m[5] == Approx(1.f).margin(0.05f));
		REQUIRE(saddle[0].m[13] > 4.5f);
		REQUIRE(saddle[0].m[13] < 5.5f);
	}
}

TEST_CASE("Victoria II flags compensate bone scale and the horse inherits it", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the bone scale check");
		return;
	}
	struct expectation {
		char const* file;
		bool compensate;
	};
	for(auto const& expected : std::array<expectation, 4>{ { { "flag.xac", true }, { "floating_flag.xac", true }, { "Horse.xac", false }, { "french_infantry.xac", false } } }) {
		INFO(expected.file);
		std::ifstream input(std::string(game_root) + "/gfx/anims/" + expected.file, std::ios::binary);
		std::vector<char> data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		REQUIRE_FALSE(data.empty());
		parsers::error_handler err(expected.file);
		emfx::xac_context actor;
		emfx::parse_xac(actor, data.data(), data.data() + data.size(), err);
		actor.compensate_scale = emfx::detect_scale_compensation(actor);
		REQUIRE(actor.compensate_scale == expected.compensate);
		std::vector<emfx::xac_mat4x4> palette;
		emfx::compose_xsm_skinning_palette(actor, {}, palette);
		for(auto const& matrix : palette)
			for(size_t i = 0; i < 16; ++i)
				REQUIRE(matrix.m[i] == Approx(i % 5 == 0 ? 1.f : 0.f).margin(0.001f));
	}
}

TEST_CASE("Victoria II artillery actors are skinned with two materials", "[gfx][xac][req-game-files]") {
	auto const* game_root = std::getenv("ALICE_TEST_VIC2_ROOT");
	if(!game_root || !*game_root) {
		SUCCEED("Set ALICE_TEST_VIC2_ROOT to enable the original artillery check");
		return;
	}
	for(auto const xac_name : { "USArt_Civilwar.xac", "CSAArt_Civilwar.xac", "germanart_pre-war.xac" }) {
		INFO(xac_name);
		std::ifstream input(std::string(game_root) + "/gfx/anims/" + xac_name, std::ios::binary);
		std::vector<char> data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		REQUIRE_FALSE(data.empty());
		parsers::error_handler err(xac_name);
		emfx::xac_context actor;
		emfx::parse_xac(actor, data.data(), data.data() + data.size(), err);
		REQUIRE(err.accumulated_errors.empty());
		REQUIRE(actor.nodes.size() <= size_t(64));
		// Material 0 is an empty exporter default; meshes use the other two.
		REQUIRE(actor.materials.size() == size_t(3));
		std::unordered_set<int32_t> used;
		for(auto const& node : actor.nodes)
			for(auto const& mesh : node.meshes)
				for(auto const& sub : mesh.submeshes) used.insert(sub.material_id);
		REQUIRE(used.size() == size_t(2));
		REQUIRE(used.contains(1));
		REQUIRE(used.contains(2));
		REQUIRE(actor.materials[2].layers[0].texture == "ArtilleryBronzeDiffuse");
	}
}
