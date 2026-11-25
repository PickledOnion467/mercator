#pragma once

#include <stdint.h>
#include <stddef.h>
#include <array>
#include <string>
#include <vector>
#include "parsers.hpp"

namespace emfx {
enum class xac_chunk_type : uint32_t {
	node = 0,
	mesh = 1,
	skinning = 2,
	material_3 = 3,
	material_layer = 4,
	material = 5,
	metadata = 7,
	unknown_10 = 10,
	node_hierachy = 11,
	material_block = 13,
	count
};

struct xac_vector2f {
	float x = 0.f;
	float y = 0.f;
};
struct xac_vector3f {
	float x = 0.f;
	float y = 0.f;
	float z = 0.f;
};
struct xac_vector4f {
	float x = 0.f;
	float y = 0.f;
	float z = 0.f;
	float w = 0.f;
};
struct xac_color_rgba {
	float r = 0.f;
	float g = 0.f;
	float b = 0.f;
	float a = 0.f;
};
struct xac_color_rgb {
	float r = 0.f;
	float g = 0.f;
	float b = 0.f;
};
struct xac_mat4x4 {
	float m[16] = { 0.f };
};

//post-parse data
struct xac_pp_actor_submesh {
	std::vector<uint32_t> indices;
	std::vector<uint32_t> bone_ids;
	int32_t material_id = -1;
	uint32_t num_vertices = 0;
	uint32_t vertex_offset = 0;
};
struct xac_pp_bone_influence {
	float weight = 0.f;
	int32_t bone_id = -1;
};
struct xac_pp_actor_mesh {
	std::vector<xac_vector4f> weights;
	std::vector<xac_vector3f> vertices;
	std::vector<xac_vector3f> normals;
	std::vector<xac_vector2f> texcoords;
	std::vector<xac_pp_bone_influence> influences;
	std::vector<xac_pp_actor_submesh> submeshes;
	std::vector<uint32_t> influence_indices;
	std::vector<uint32_t> influence_starts;
	std::vector<uint32_t> influence_counts;
};
// GPU-ready four-influence payload. XAC permits a variable number of
// influences per vertex; the renderer consumes the highest four, normalized.
struct xac_vertex_skinning {
	std::array<uint32_t, 4> bone_ids = { 0, 0, 0, 0 };
	xac_vector4f weights = { 1.f, 0.f, 0.f, 0.f };
};
struct xac_pp_actor_node {
	std::string name;
	std::vector<xac_pp_actor_mesh> meshes;
	xac_vector4f rotation;
	xac_vector4f scale_rotation;
	xac_vector3f position;
	xac_vector3f scale;
	xac_mat4x4 transform;
	int32_t parent_id = -1;
	int32_t collision_mesh = -1;
	int32_t visual_mesh = -1;
};
enum class xac_pp_material_map_type : uint8_t {
	none = 0,
	diffuse = 2,
	specular = 3
};
struct xac_pp_actor_material_layer {
	std::string texture;
	float amount = 0.f;
	float u_offset = 0.f;
	float v_offset = 0.f;
	float u_tiling = 0.f;
	float v_tiling = 0.f;
	float rotation = 0.f; //radians?
	int16_t material_id = -1;
	xac_pp_material_map_type map_type = xac_pp_material_map_type::none;
};
struct xac_pp_actor_material {
	std::string name;
	std::vector<xac_pp_actor_material_layer> layers;
	xac_color_rgba ambient_color;
	xac_color_rgba diffuse_color;
	xac_color_rgba specular_color;
	xac_color_rgba emissive_color;
	float shine = 1.f;
	float shine_strength = 1.f;
	float opacity = 1.f;
	float ior = 1.f;
	bool double_sided = false;
	bool wireframe = false;
};
struct xac_context {
	std::vector<xac_pp_actor_node> root_nodes;
	std::vector<xac_pp_actor_node> nodes;
	std::vector<xac_pp_actor_material> materials;
	uint32_t max_standard_materials = 0; // Normal standard materials (diffuse, ambient, normal, etc)
	uint32_t max_fx_materials = 0; // Especial effect materials (smoke, fire, glow, etc)
	// True when a node's scale applies to its own vertices and direct children's
	// offsets only (Maya segment scale compensation). See detect_scale_compensation.
	bool compensate_scale = false;
	bool ignore_length = false; // Length of chunks sometimes doesn't align with their true size
};

// EMFX motion (.xsm) data.  XAC supplies the bind skeleton; XSM supplies
// the time-varying local transforms used to animate that skeleton.
struct xsm_quat16 { int16_t x = 0, y = 0, z = 0, w = 32767; };
struct xsm_position_key { xac_vector3f value; float time = 0.f; };
struct xsm_rotation_key { xac_vector4f value; float time = 0.f; };
struct xsm_submotion {
	std::string node_name;
	xac_vector4f pose_rotation;
	xac_vector4f bind_rotation;
	xac_vector4f pose_scale_rotation;
	xac_vector4f bind_scale_rotation;
	xac_vector3f pose_position;
	xac_vector3f pose_scale = { 1.f, 1.f, 1.f };
	xac_vector3f bind_position;
	xac_vector3f bind_scale = { 1.f, 1.f, 1.f };
	std::vector<xsm_position_key> position_keys;
	std::vector<xsm_rotation_key> rotation_keys;
	std::vector<xsm_position_key> scale_keys;
	std::vector<xsm_rotation_key> scale_rotation_keys;
};
struct xsm_context {
	uint32_t fps = 0;
	float duration = 0.f;
	std::vector<xsm_submotion> submotions;
};

// One local bone transform sampled from an XSM at a particular time.  The
// renderer will match `node_name` against the XAC skeleton before composing
// these into world/bone matrices.
struct xsm_sampled_submotion {
	std::string node_name;
	xac_vector3f position;
	xac_vector4f rotation;
	xac_vector3f scale = { 1.f, 1.f, 1.f };
	xac_vector4f scale_rotation = { 1.f, 0.f, 0.f, 0.f };
};

template<typename T>
T parse_xac_any_binary(const char** start, const char* end, parsers::error_handler& err) {
	// Reading an object that ends exactly at the end of its chunk/file is valid.
	// The old >= check rejected that final object, which in turn made valid XAC
	// chunks look truncated.
	if(*start > end || size_t(end - *start) < sizeof(T)) {
		err.accumulated_errors += "buffer overflow access! (" + err.file_name + ")\n";
		return T{};
	}
	T obj = *reinterpret_cast<const T*>(*start);
	*start += sizeof(T);
	return obj;
}

const char* parse_xac_cstring(const char* start, const char* end, parsers::error_handler& err);
const char* parse_xac_cstring_nodiscard(std::string& out, const char* start, const char* end, parsers::error_handler& err);

struct xac_metadata_chunk_header {
	uint32_t reposition_mask = 0;
	int32_t reposition_node = 0;
	uint8_t exporter_major_version = 0;
	uint8_t exporter_minor_version = 0;
	uint8_t unused[2] = { 0 };
	float retarget_root_offset = 0.f;
};

struct xac_material_block_v1_chunk_header {
	uint32_t num_total_materials = 0;
	uint32_t num_standard_materials = 0;
	uint32_t num_fx_materials = 0;
};

struct xac_material_v2_chunk_header {
	xac_color_rgba ambient_color;
	xac_color_rgba diffuse_color;
	xac_color_rgba specular_color;
	xac_color_rgba emissive_color;
	float shine = 1.f;
	float shine_strength = 1.f;
	float opacity = 1.f;
	float ior = 1.f;
	bool double_sided = false;
	bool wireframe = false;
	uint8_t unused = 0;
	uint8_t num_layers = 0;
};
struct xac_material_layer_v2_header {
	float amount = 1.f;
	float u_offset = 0.f;
	float v_offset = 0.f;
	float u_tiling = 0.f;
	float v_tiling = 0.f;
	float rotation = 0.f; //radians?
	int16_t material_id = -1;
	uint8_t map_type = 0;
	uint8_t unused = 0;
};

struct xac_node_hierachy_v1_chunk_header {
	uint32_t num_nodes = 0;
	uint32_t num_root_nodes = 0;
};
struct xac_node_hierachy_v1_node_header {
	xac_vector4f rotation;
	xac_vector4f scale_rotation;
	xac_vector3f position;
	xac_vector3f scale;
	float unused[3] = { 0 };
	uint32_t unknown[2] = { 0 };
	int32_t parent_id = -1;
	uint32_t num_children = 0;
	int32_t include_in_bounds_calc = 0;
	xac_mat4x4 transform;
	float importance_factor = 0.f;
};

// Older exports (the Spanish, Arab, African and South American actors) store one
// bone per chunk instead of a hierarchy chunk.
struct xac_node_v3_chunk_header {
	xac_vector4f rotation;
	xac_vector4f scale_rotation;
	xac_vector3f position;
	xac_vector3f scale;
	float unused[3] = { 0 };
	int32_t unknown = -1;
	int32_t parent_id = -1;
	uint32_t flags = 0;
	xac_mat4x4 transform;
};

struct xac_mesh_v1_chunk_header {
	int32_t node_id = -1;
	uint32_t num_influence_ranges = 0;
	uint32_t num_vertices = 0;
	uint32_t num_indices = 0;
	uint32_t num_sub_meshes = 0;
	uint32_t num_attribute_layers = 0;
	uint8_t is_collision_mesh = 0;
	uint8_t unused[3] = { 0 };
	// vertex blocks[vertex_block_count]
};
struct xac_vertex_block_v1_header {
	uint32_t ident = 0;
	uint32_t size = 0;
	uint8_t keep_original = 0;
	uint8_t is_scale_factor = 0;
	uint8_t unused[2] = { 0, 0 };
	// data[size * count];
};
enum class xac_vertex_block_v1_type : uint32_t {
	vertex = 0,
	normal = 1,
	weight = 2,
	texcoord = 3,
	color32 = 4,
	influence_indices = 5,
	color128 = 6,
	count
};
struct xac_submesh_v1_header {
	uint32_t num_indices = 0;
	uint32_t num_vertices = 0;
	int32_t material_id = -1;
	uint32_t num_bones = 0;
};

struct xac_skinning_v3_chunk_header {
	int32_t node_id = -1;
	uint32_t num_local_bones = 0;
	uint32_t num_influences = 0;
	uint8_t is_for_collision_mesh = 0;
	uint8_t unused[3] = { 0, 0, 0 };
	// vertex blocks[vertex_block_count]
};
// Identical to version 3 except that the number of local bones is absent.
struct xac_skinning_v2_chunk_header {
	int32_t node_id = -1;
	uint32_t num_influences = 0;
	uint8_t is_for_collision_mesh = 0;
	uint8_t unused[3] = { 0, 0, 0 };
};
struct xac_skinning_v3_influence_entry {
	float weight = 0.f;
	int16_t bone_id = -1;
	uint8_t unused[2] = { 0 };
};
struct xac_skinning_v3_influence_range {
	uint32_t first_influence_index = 0;
	uint32_t num_influences = 0;
};

struct xac_header {
	uint8_t ident[4] = { 'X', 'A', 'C', ' ' };
	uint8_t major_version = 1;
	uint8_t minor_version = 0;
	uint8_t big_endian = 0;
	uint8_t multiply_order = 0;
};
struct xac_chunk_header {
	uint32_t ident = 0;
	uint32_t len = 0;
	uint32_t version = 0;
	// data[len]
};

void parse_xac(xac_context& context, const char* start, const char* end, parsers::error_handler& err);
void finish(xac_context& context);
bool parse_xsm(xsm_context& context, const char* start, const char* end, parsers::error_handler& err);
void sample_xsm_pose(xsm_context const& context, float time, std::vector<xsm_sampled_submotion>& out);
// Compose the XAC hierarchy using sampled XSM local transforms.  This is the
// CPU half of the future skinning path: callers can upload the resulting
// parent-first global matrices as a bone palette without modifying static-map
// mesh loading.
void compose_xsm_global_pose(xac_context const& actor, std::vector<xsm_sampled_submotion> const& sampled,
    std::vector<xac_mat4x4>& out);
// Produce GPU skinning matrices in node order. Each entry maps a vertex from
// its XAC bind pose to the sampled XSM pose: global_pose * inverse(bind_pose).
// A singular bind transform produces identity for that node, keeping malformed
// mod assets from propagating NaNs into a renderer.
void compose_xsm_skinning_palette(xac_context const& actor, std::vector<xsm_sampled_submotion> const& sampled,
    std::vector<xac_mat4x4>& out);
// XAC files do not record whether bone scale is inherited, and both kinds are
// shipped (Horse.xac inherits, flag.xac compensates). Compares how closely the
// bind skeleton fits the vertices it drives under each rule.
bool detect_scale_compensation(xac_context const& actor);
// XAC data is left-handed (Left_* bones are at +X of a figure facing -Z) and
// Y-up; the map is right-handed with up at -Y. Flipping Y alone converts both,
// which reverses the triangle winding: draw with clockwise front faces. The
// avatars.gfx actor scale is applied at the same time.  Skinned vertices use the point conversion and the
// palette uses the matching conjugation, so that for every palette matrix M:
//   map_palette(M) * to_map(v) == to_map(M * v)
// In particular bone translations receive the same scale as the vertices.
xac_vector3f xac_point_to_map_space(xac_vector3f p, float scale);
void xac_skinning_to_map_space(std::vector<xac_mat4x4> const& palette, float scale, std::vector<xac_mat4x4>& out);
// Produce the rigid palette for a separately-authored attachment actor.  The
// attachment vertices are baked in their own bind hierarchy, so every one of
// its bones receives the current global transform of the named parent node.
// Returns false for an absent node, mismatched palette, or non-finite result.
bool compose_xsm_attachment_palette(xac_context const& parent_actor,
    std::vector<xac_mat4x4> const& parent_skinning_palette, std::string const& parent_node_name,
    size_t attachment_bone_count, std::vector<xac_mat4x4>& out);
// Retarget an XSM whose serialized bind skeleton differs from the XAC actor.
// The result maps the actor's bind-space vertices to the sampled clip pose:
// actor_bind * inverse(clip_bind) * clip_sample * inverse(actor_bind).
// At the XSM bind pose this is identity by construction.
void compose_xsm_retargeted_skinning_palette(xac_context const& actor, xsm_context const& motion,
    std::vector<xsm_sampled_submotion> const& sampled, std::vector<xac_mat4x4>& out);
// Convert one variable-width XAC influence range into the fixed vertex format
// used by the shader. Invalid/missing data intentionally falls back to bone 0
// at full weight so malformed mod files remain drawable.
xac_vertex_skinning extract_xac_vertex_skinning(xac_pp_actor_mesh const& mesh, size_t vertex_index, size_t bone_count, uint32_t fallback_bone = 0);
}
