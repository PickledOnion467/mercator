#include "xac.hpp"
#include "parsers.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <unordered_map>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

/*
==========================================================================================================
FOR XAC FILES
https://web.archive.org/web/20140816034951/https://dl.dropboxusercontent.com/u/60681258/xr/xac.txt
vec3d = float x, float y, float z
vec4d = float x, float y, float z, float w
quat = float x, float y, float z, float w
string = uint32 len, char[len]
matrix44 = vec4d col1, vec4d col2, vec4d col3, vec4d pos

file:
	byte magic[4] = 58 41 43 20 ("XAC ")
	byte majorVersion = 1
	byte minorVersion = 0
	byte bBigEndian
	byte multiplyOrder

	chunk[...]
		int32 chunkType
		int32 length (sometimes incorrect!)
		int32 version
		byte data[length]

chunk 7: metadata (v2)
	uint32 repositionMask
		1 = repositionPos
		2 = repositionRot
		4 = repositionScale
	int32 repositioningNode
	byte exporterMajorVersion
	byte exporterMinorVersion
	byte unused[2]
	float retargetRootOffset
	string sourceApp
	string origFileName
	string exportDate
	string actorName

chunk B: node hierarchy (v1)
	int32 numNodes
	int32 numRootNodes (number of nodes with parentId = -1)

	NodeData[numNodes]
		quat rotation
		quat scaleRotation
		vec3d position
		vec3d scale
		float unused[3]
		int32 -1 (?)
		int32 -1 (?)
		int32 parentNodeId (index of parent node or -1 for root nodes)
		int32 numChildNodes (number of nodes with parentId = this node's index)
		int32 bIncludeInBoundsCalc
		matrix44 transform
		float fImportanceFactor
		string name

chunk D: material totals (v1)
	int32 numTotalMaterials
	int32 numStandardMaterials
	int32 numFxMaterials

chunk 3: material definition (v2)
	vec4d ambientColor
	vec4d diffuseColor
	vec4d specularColor
	vec4d emissiveColor
	float shine
	float shineStrength
	float opacity
	float ior
	byte bDoubleSided
	byte bWireframe
	byte unused
	byte numLayers
	string name

	Layer[numLayers]:
		float amount
		float uOffset
		float vOffset
		float uTiling
		float vTiling
		float rotationInRadians
		int16 materialId (index of the material this layer belongs to = number of preceding chunk 3's)
		byte mapType
		byte unused
		string texture

chunk 1: mesh (v1)
	int32 nodeId
	int32 numInfluenceRanges
	int32 numVertices (total number of vertices of submeshes)
	int32 numIndices  (total number of indices of submeshes)
	int32 numSubMeshes
	int32 numAttribLayers
	byte bIsCollisionMesh (each node can have 1 visual mesh and 1 collision mesh)
	byte pad[3]

	VerticesAttribute[numAttribLayers]
		int32 type (determines meaning of data)
			0 = positions (vec3d)
			1 = normals (vec3d)
			2 = tangents (vec4d)
			3 = uv coords (vec2d)
			4 = 32-bit colors (uint32)
			5 = influence range indices (uint32) - index into the InfluenceRange[] array of chunk 2, indicating the bones that affect it
			6 = 128-bit colors

			typically: 1x positions, 1x normals, 2x tangents, 2x uv, 1x colors, 1x influence range indices
		int32 attribSize (size of 1 attribute, for 1 vertex)
		byte bKeepOriginals
		byte bIsScaleFactor
		byte pad[2]
		byte data[numVertices * attribSize]

	SubMesh[numSubMeshes]
		int32 numIndices
		int32 numVertices
		int32 materialId
		int32 numBones
		int32 relativeIndices[numIndices] (actual index = relative index + total number of vertices of preceding submeshes. each group of 3 sequential indices (vertices) defines a polygon)
		int32 boneIds[numBones] (unused)

chunk 2: skinning (v3)
	int32 nodeId
	int32 numLocalBones (number of distinct boneId's in InfluenceData)
	int32 numInfluences
	byte bIsForCollisionMesh
	byte pad[3]

	InfluenceData[numInfluences]
		float fWeight (0..1)   (for every vertex, the resulting transformed position is calculated for every influencing bone;
		int16 boneId            the final position is the weighted average of these positions using fWeight as weight)
		byte pad[2]

	InfluenceRange[bIsForCollisionMesh ? nodes[nodeId].colMesh.numInfluenceRanges : nodes[nodeId].visualMesh.numInfluenceRanges]
		int32 firstInfluenceIndex (index into InfluenceData)
		int32 numInfluences (number of InfluenceData entries relevant for one or more vertices, starting at firstInfluenceIndex)

chunk C: morph targets (v1)
	int32 numMorphTargets
	int32 lodMorphTargetIdx (presumably always 0; this is the index of a *collection* of numMorphTargets morph targets, not an
							 individual target, and an EmoActor only has one such collection)

	MorphTarget[numMorphTargets]
		float fRangeMin (at runtime, fMorphAmount must be >= fRangeMin)
		float fRangeMax (at runtime, fMorphAmount must be <= fRangeMax)
		int32 lodLevel (LOD of visual mesh; presumably always 0)
		int32 numDeformations
		int32 numTransformations
		int32 phonemeSetBitmask (indicates which phonemes the morph target can be used for - facial animation)
			0x1: neutral
			0x2: M, B, P, X
			0x4: AA, AO, OW
			0x8: IH, AE, AH, EY, AY, H
			0x10: AW
			0x20: N, NG, CH, J, DH, D, G, T, K, Z, ZH, TH, S, SH
			0x40: IY, EH, Y
			0x80: UW, UH, OY
			0x100: F, V
			0x200: L, EL
			0x400: W
			0x800: R, ER

		string name

		Deformation[numDeformations]
			int32 nodeId
			float fMinValue
			float fMaxValue
			int32 numVertices
			DeformVertex16 positionOffsets[numVertices]
				uint16 x (fXOffset = fMinValue + (fMaxValue - fMinValue)*(x / 65535); vecDeformedPos.fX = vecPos.fX + fXOffset*fMorphAmount)
				uint16 y
				uint16 z
			DeformVertex8 normalOffsets[numVertices]
				byte x (fXOffset = x/127.5 - 1.0; vecDeformedNormal.fX = vecNormal.fX + fXOffset * fMorphAmount)
				byte y
				byte z
			DeformVertex8 tangentOffsets[numVertices] (offsets for first tangent)
			uint32 vertexIndices[numVertices] (index of the node's visual mesh vertex which the offsets apply to)

		Transformation[numTransformations] (appears to be unused, i.e. numTransformations = 0)
			int32 nodeId
			quat rotation
			quat scaleRotation
			vec3d pos
			vec3d scale

==========================================================================================================
FOR XSM FILES
https://web.archive.org/web/20140816034945/https://dl.dropboxusercontent.com/u/60681258/xr/xsm.txt
vec3d = float x, float y, float z
quat16 = int16 x, int16 y, int16 z, int16 w; fX = x / 32767
string = uint32 len, char[len]

file:
	byte magic[4] = 58 53 4D 20 ("XSM ")
	byte majorVersion = 1
	byte minorVersion = 0
	byte bBigEndian
	byte pad

	chunk[...]
		int32 chunkType
		int32 length
		int32 version
		byte data[length]

chunk C9: metadata (v2)
	float unused = 1.0f
	float fMaxAcceptableError
	int32 fps
	byte exporterMajorVersion
	byte exporterMinorVersion
	byte pad[2]
	string sourceApp
	string origFileName
	string exportDate
	string motionName

chunk CA: bone animation (v2)
	int32 numSubMotions
	SkeletalSubMotion[numSubMotions]:
		quat16 poseRot
		quat16 bindPoseRot
		quat16 poseScaleRot
		quat16 bindPoseScaleRot
		vec3D posePos
		vec3D poseScale
		vec3D bindPosePos
		vec3D bindPoseScale
		int32 numPosKeys
		int32 numRotKeys
		int32 numScaleKeys
		int32 numScaleRotKeys
		float fMaxError
		string nodeName

		// fTime of first item in each array must be 0

		PosKey[numPosKeys]:
			vec3d pos
			float fTime

		RotKey[numRotKeys]:
			quat16 rot
			float fTime

		ScaleKey[numScaleKeys]:
			vec3d scale
			float fTime

		ScaleRotKey[numScaleRotKeys]:
			quat16 rot
			float fTime
*/

namespace emfx {
const char* parse_xac_cstring(const char* start, const char* end, parsers::error_handler& err) {
	auto const len = parse_xac_any_binary<uint32_t>(&start, end, err);
	if(size_t(end - start) < size_t(len)) {
		err.accumulated_errors += "String exceeds XAC buffer (" + err.file_name + ")\n";
		return end;
	}
	return start + len;
}

const char* parse_xac_cstring_nodiscard(std::string& out, const char* start, const char* end, parsers::error_handler& err) {
	auto const len = parse_xac_any_binary<uint32_t>(&start, end, err);
	if(size_t(end - start) < size_t(len)) {
		err.accumulated_errors += "String exceeds XAC buffer (" + err.file_name + ")\n";
		out.clear();
		return end;
	}
	// std::string owns its terminator; writing out[len] after resize(len) was
	// an out-of-bounds write.  assign handles empty names safely as well.
	out.assign(start, start + len);
	return start + len;
}

const char* parse_xac_metadata_v2(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const mh = parse_xac_any_binary<xac_metadata_chunk_header>(&start, end, err);
#ifdef XAC_DEBUG
	std::printf("program-name=%s\n", start + 4);
#endif
	start = parse_xac_cstring(start, end, err);
#ifdef XAC_DEBUG
	std::printf("workspace-folder-name=%s\n", start + 4);
#endif
	start = parse_xac_cstring(start, end, err);
#ifdef XAC_DEBUG
	std::printf("edition-or-creation-date=%s\n", start + 4);
#endif
	start = parse_xac_cstring(start, end, err);
#ifdef XAC_DEBUG
	std::printf("name-of-the-model=%s\n", start + 4);
#endif
	start = parse_xac_cstring(start, end, err);
	return start;
}

const char* parse_xac_material_block_v1(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const mh = parse_xac_any_binary<xac_material_block_v1_chunk_header>(&start, end, err);
#ifdef XAC_DEBUG
	std::printf("NumStd=%u,NumFx=%u\n", mh.num_standard_materials, mh.num_fx_materials);
#endif
	context.max_standard_materials = mh.num_standard_materials;
	context.max_fx_materials = mh.num_fx_materials;
	return start;
}

const char* parse_xac_material_v2(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const mh = parse_xac_any_binary<xac_material_v2_chunk_header>(&start, end, err);
	std::string name = "";
	start = parse_xac_cstring_nodiscard(name, start, end, err);
#ifdef XAC_DEBUG
	std::printf("Name=%s,NumLayers=%u,sz=%zu\n", name.c_str(), mh.num_layers, sizeof(xac_material_v2_chunk_header));
#endif
	xac_pp_actor_material mat;
	mat.ambient_color = mh.ambient_color;
	mat.diffuse_color = mh.diffuse_color;
	mat.double_sided = mh.double_sided;
	mat.emissive_color = mh.emissive_color;
	mat.ior = mh.ior;
	mat.opacity = mh.opacity;
	mat.shine = mh.shine;
	mat.shine_strength = mh.shine_strength;
	mat.specular_color = mh.specular_color;
	mat.wireframe = mh.wireframe;
	mat.name = name;
	for(uint8_t i = 0; i < mh.num_layers; ++i) {
		auto const mlh = parse_xac_any_binary<xac_material_layer_v2_header>(&start, end, err);
		std::string layer_name = "";
		start = parse_xac_cstring_nodiscard(layer_name, start, end, err);
#ifdef XAC_DEBUG
		std::printf("Name=%s,sz=%zu+%zu,MapType=%u\n", name.c_str(), sizeof(xac_material_layer_v2_header), name.size(), mlh.map_type);
#endif
		xac_pp_actor_material_layer layer;
		layer.amount = mlh.amount;
		layer.u_offset = mlh.u_offset;
		layer.v_offset = mlh.v_offset;
		layer.u_tiling = mlh.u_tiling;
		layer.v_tiling = mlh.v_tiling;
		layer.rotation = mlh.rotation;
		layer.material_id = mlh.material_id;
		layer.map_type = xac_pp_material_map_type(mlh.map_type);
		layer.texture = layer_name;
		mat.layers.push_back(layer);
	}
	context.materials.push_back(mat);
	if(context.materials.size() > context.max_standard_materials) {
		err.accumulated_errors += "File reports maximum standard materials = " + std::to_string(context.max_standard_materials) + ", but the file defines more materials than that on " + err.file_name + "\n";
	}
	// Length does NOT align with the true size of the chunk!
	context.ignore_length = true;
	return start;
}

const char* parse_xac_node_hierachy_v1(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const ch = parse_xac_any_binary<xac_node_hierachy_v1_chunk_header>(&start, end, err);
	if(int32_t(ch.num_nodes) <= 0) {
		err.accumulated_errors += "Unexpected number of nodes (on NodeHierachy) on " + err.file_name + "\n";
		return start;
	}
	if(int32_t(ch.num_root_nodes) <= 0) {
		err.accumulated_errors += "Unexpected number of RootNodes (on NodeHierachy) on " + err.file_name + "\n";
		return start;
	}
	for(uint32_t i = 0; i < ch.num_nodes; i++) {
		auto const mh = parse_xac_any_binary<xac_node_hierachy_v1_node_header>(&start, end, err);
		std::string name = "";
		start = parse_xac_cstring_nodiscard(name, start, end, err);
#ifdef XAC_DEBUG
		std::printf(">(Id=%u),Name=%s,IIBC=%x,Imp=%f,ParentId=%i,NumChild=%u,Unk=%x,%x\n", i, name.c_str(), mh.include_in_bounds_calc, mh.importance_factor, mh.parent_id, mh.num_children, mh.unknown[0], mh.unknown[1]);
#endif
		xac_pp_actor_node node;
		node.name = name;
		node.position = mh.position;
		node.rotation = mh.rotation;
		node.scale_rotation = mh.scale_rotation;
		node.scale = mh.scale;
		node.transform = mh.transform;
		node.parent_id = mh.parent_id;
		if(mh.parent_id == -1) {
			context.root_nodes.push_back(node);
		} else {
			if(size_t(mh.parent_id) >= context.nodes.size()) {
				err.accumulated_errors += "Specified actor node " + node.name + " before parent " + err.file_name + "\n";
				return start;
			}
		}
		context.nodes.push_back(node);
	}
	return start;
}

const char* parse_xac_node_v3(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const nh = parse_xac_any_binary<xac_node_v3_chunk_header>(&start, end, err);
	xac_pp_actor_node node;
	start = parse_xac_cstring_nodiscard(node.name, start, end, err);
	node.position = nh.position;
	node.rotation = nh.rotation;
	node.scale_rotation = nh.scale_rotation;
	node.scale = nh.scale;
	node.transform = nh.transform;
	node.parent_id = nh.parent_id;
	if(nh.parent_id < -1 || nh.parent_id >= int32_t(context.nodes.size())) {
		err.accumulated_errors += "Specified actor node " + node.name + " before parent " + err.file_name + "\n";
		return start;
	}
	if(nh.parent_id == -1)
		context.root_nodes.push_back(node);
	context.nodes.push_back(node);
	return start;
}

// Version 1 materials have the fields of version 2, but their layers follow in chunks of their own.
const char* parse_xac_material_v1(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const mh = parse_xac_any_binary<xac_material_v2_chunk_header>(&start, end, err);
	xac_pp_actor_material mat;
	start = parse_xac_cstring_nodiscard(mat.name, start, end, err);
	mat.ambient_color = mh.ambient_color;
	mat.diffuse_color = mh.diffuse_color;
	mat.specular_color = mh.specular_color;
	mat.emissive_color = mh.emissive_color;
	mat.shine = mh.shine;
	mat.shine_strength = mh.shine_strength;
	mat.opacity = mh.opacity;
	mat.ior = mh.ior;
	mat.double_sided = mh.double_sided;
	mat.wireframe = mh.wireframe;
	context.materials.push_back(mat);
	return start;
}

const char* parse_xac_material_layer_v2(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const mlh = parse_xac_any_binary<xac_material_layer_v2_header>(&start, end, err);
	xac_pp_actor_material_layer layer;
	start = parse_xac_cstring_nodiscard(layer.texture, start, end, err);
	layer.amount = mlh.amount;
	layer.u_offset = mlh.u_offset;
	layer.v_offset = mlh.v_offset;
	layer.u_tiling = mlh.u_tiling;
	layer.v_tiling = mlh.v_tiling;
	layer.rotation = mlh.rotation;
	layer.material_id = mlh.material_id;
	layer.map_type = xac_pp_material_map_type(mlh.map_type);
	if(mlh.material_id < 0 || size_t(mlh.material_id) >= context.materials.size()) {
		err.accumulated_errors += "Material layer without a material (" + err.file_name + ")\n";
		return start;
	}
	context.materials[size_t(mlh.material_id)].layers.push_back(layer);
	return start;
}

const char* parse_xac_mesh_v1(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	auto const cd = parse_xac_any_binary<xac_mesh_v1_chunk_header>(&start, end, err);
	if(cd.node_id >= int32_t(context.nodes.size())) {
		err.accumulated_errors += "Object references OOB node (" + err.file_name + ")\n";
		return start;
	}
#ifdef XAC_DEBUG
	std::printf("N-AttribLayers=%u\n", cd.num_attribute_layers);
	std::printf("IsCollision=%u,Pad=%u,%u,%u\n", cd.is_collision_mesh, cd.unused[0], cd.unused[1], cd.unused[2]);
#endif
	// Parse vertex blocks
	xac_pp_actor_mesh obj{};
	obj.influence_starts.resize(size_t(cd.num_influence_ranges), 0);
	obj.influence_counts.resize(size_t(cd.num_influence_ranges), 0);
	for(uint32_t i = 0; i < cd.num_attribute_layers; ++i) {
		auto const vbh = parse_xac_any_binary<xac_vertex_block_v1_header>(&start, end, err);
#ifdef XAC_DEBUG
		std::printf("T=%u,AttribSize=%u,NumVertices=%u,IsKeep=%u,IsScale=%u\n", vbh.ident, vbh.size, cd.num_vertices, vbh.keep_original, vbh.is_scale_factor);
#endif
		for(uint32_t j = 0; j < cd.num_vertices; ++j) {
			switch(xac_vertex_block_v1_type(vbh.ident)) {
			case xac_vertex_block_v1_type::normal:
				if(vbh.size != sizeof(xac_vector3f)) {
					err.accumulated_errors += "Attribute size doesn't match! [normal] (" + err.file_name + ")\n";
					start += vbh.size;
				} else {
					auto const normal = parse_xac_any_binary<xac_vector3f>(&start, end, err);
					obj.normals.push_back(normal);
				}
				break;
			case xac_vertex_block_v1_type::vertex:
				if(vbh.size != sizeof(xac_vector3f)) {
					err.accumulated_errors += "Attribute size doesn't match! [vertex] (" + err.file_name + ")\n";
					start += vbh.size;
				} else {
					auto const vertex = parse_xac_any_binary<xac_vector3f>(&start, end, err);
					obj.vertices.push_back(vertex);
				}
				break;
			case xac_vertex_block_v1_type::texcoord:
				if(vbh.size != sizeof(xac_vector2f)) {
					err.accumulated_errors += "Attribute size doesn't match! [texcoord] (" + err.file_name + ")\n";
					start += vbh.size;
				} else {
					auto const texcoord = parse_xac_any_binary<xac_vector2f>(&start, end, err);
					obj.texcoords.push_back(texcoord);
				}
				break;
			case xac_vertex_block_v1_type::weight:
				if(vbh.size != sizeof(xac_vector4f)) {
					err.accumulated_errors += "Attribute size doesn't match! [weight] (" + err.file_name + ")\n";
					start += vbh.size;
				} else {
					auto const weight = parse_xac_any_binary<xac_vector4f>(&start, end, err);
					obj.weights.push_back(weight);
				}
				break;
			case xac_vertex_block_v1_type::influence_indices:
				if(vbh.size != sizeof(uint32_t)) {
					err.accumulated_errors += "Attribute size doesn't match! [influenceRange] (" + err.file_name + ")\n";
					start += vbh.size;
				} else {
					auto const influence_index = parse_xac_any_binary<uint32_t>(&start, end, err);
					obj.influence_indices.push_back(influence_index);
				}
				break;
			default:
				err.accumulated_warnings += "Unknown vertex block type " + std::to_string(vbh.ident) + " on " + err.file_name + "\n";
				start += vbh.size;
				break;
			}
		}
	}
	uint32_t vertex_offset = 0;
	for(uint32_t i = 0; i < cd.num_sub_meshes; i++) {
		auto const smh = parse_xac_any_binary<xac_submesh_v1_header>(&start, end, err);
#ifdef XAC_DEBUG
		std::printf("SubObj,NumInd=%u,NumVert=%u,NumBone=%u\n", smh.num_indices, smh.num_vertices, smh.num_bones);
#endif
		if((int32_t(smh.num_indices) % 3) != 0) {
			err.accumulated_warnings += "Indices not divisible by 3 " + std::to_string(smh.num_indices) + " (" + err.file_name + ")\n";
		}
		if(int32_t(smh.num_indices) < 0) {
			err.accumulated_warnings += "Invalid number of indices " + std::to_string(smh.num_indices) + " (" + err.file_name + ")\n";
		}
		if(int32_t(smh.num_bones) < 0) {
			err.accumulated_warnings += "Invalid number of bones " + std::to_string(smh.num_bones) + " (" + err.file_name + ")\n";
		}
		xac_pp_actor_submesh sub{};
		sub.material_id = smh.material_id;
		sub.num_vertices = smh.num_vertices;
		sub.vertex_offset = vertex_offset;
		for(uint32_t j = 0; j < smh.num_indices; j++) {
			auto index = parse_xac_any_binary<uint32_t>(&start, end, err);
			if(index >= smh.num_vertices) {
				err.accumulated_warnings += "submeshes index oob " + std::to_string(int32_t(index)) + " (" + err.file_name + ")\n";
			}
			sub.indices.push_back(index);
		}
		for(uint32_t j = 0; j < smh.num_bones; j++) {
			auto index = parse_xac_any_binary<uint32_t>(&start, end, err);
			sub.bone_ids.push_back(index);
		}
		obj.submeshes.push_back(sub);
		vertex_offset += smh.num_vertices;
	}
	auto& node = context.nodes[cd.node_id];
	if(cd.is_collision_mesh) {
		if(node.collision_mesh >= 0)
			err.accumulated_errors += "More than 1 collision object (" + err.file_name + ")\n";
		//assert(node.meshes.size() < std::numeric_limits<int32_t>::max());
		node.collision_mesh = int32_t(node.meshes.size());
	} else {
		if(node.visual_mesh >= 0)
			err.accumulated_errors += "More than 1 visual object (" + err.file_name + ")\n";
		//assert(node.meshes.size() < std::numeric_limits<int32_t>::max());
		node.visual_mesh = int32_t(node.meshes.size());
	}
	//
	if(vertex_offset != cd.num_vertices) {
		err.accumulated_warnings += "Object total meshes doesn't add up to subojects " + std::to_string(vertex_offset) + " != " + std::to_string(cd.num_vertices) + " (" + err.file_name + ")\n";
	}
	node.meshes.push_back(obj);
	return start;
}

const char* parse_xac_skinning(xac_context& context, const char* start, const char* end, const char* chunk_end, uint32_t version, parsers::error_handler& err) {
	// Keep the compatibility parser inside the skinning chunk.  A few shipped
	// Victoria II XACs contain one more complete influence range than the mesh
	// header declares; treating that range as the next chunk desynchronizes the
	// entire file.  Accept complete trailing ranges instead.
	if(chunk_end > end)
		chunk_end = end;
	xac_skinning_v3_chunk_header sh{};
	if(version == 2) {
		auto const old_header = parse_xac_any_binary<xac_skinning_v2_chunk_header>(&start, end, err);
		sh.node_id = old_header.node_id;
		sh.num_influences = old_header.num_influences;
		sh.is_for_collision_mesh = old_header.is_for_collision_mesh;
	} else {
		sh = parse_xac_any_binary<xac_skinning_v3_chunk_header>(&start, end, err);
	}
#ifdef XAC_DEBUG
	std::printf("NInfluences=%u\n", sh.num_influences);
#endif
	std::vector<xac_skinning_v3_influence_entry> influence_data;
	for(uint32_t i = 0; i < sh.num_influences; i++) {
		auto const influence = parse_xac_any_binary<xac_skinning_v3_influence_entry>(&start, end, err);
		influence_data.push_back(influence);
	}
	if(sh.node_id >= int32_t(context.nodes.size())) {
		err.accumulated_errors += "Referencing a node in bone data which is OOB (" + err.file_name + ")\n";
		return start;
	} else if(sh.node_id < 0) {
		err.accumulated_errors += "Bone with no associated node (" + err.file_name + ")\n";
		return start;
	}
	//
	auto& node = context.nodes[sh.node_id];
	if(sh.is_for_collision_mesh) {
		if(node.collision_mesh >= 0) {
			auto& obj = node.meshes[node.collision_mesh];
			for(const auto& influence : influence_data) {
				xac_pp_bone_influence bone_influence{};
				bone_influence.weight = influence.weight;
				bone_influence.bone_id = influence.bone_id;
				obj.influences.push_back(bone_influence);
			}
			for(uint32_t i = 0; i < uint32_t(obj.influence_starts.size()); i++) {
				auto const range = parse_xac_any_binary<xac_skinning_v3_influence_range>(&start, end, err);
				obj.influence_starts[i] = range.first_influence_index;
				obj.influence_counts[i] = range.num_influences;
			}
			while(size_t(chunk_end - start) >= sizeof(xac_skinning_v3_influence_range)) {
				auto const range = parse_xac_any_binary<xac_skinning_v3_influence_range>(&start, chunk_end, err);
				obj.influence_starts.push_back(range.first_influence_index);
				obj.influence_counts.push_back(range.num_influences);
			}
		} else {
			err.accumulated_errors += "Collision mesh not defined for \"" + node.name + "\" (" + err.file_name + ")\n";
			return start;
		}
	} else {
		if(node.visual_mesh >= 0) {
			auto& obj = node.meshes[node.visual_mesh];
			for(const auto& influence : influence_data) {
				xac_pp_bone_influence bone_influence{};
				bone_influence.weight = influence.weight;
				bone_influence.bone_id = influence.bone_id;
				obj.influences.push_back(bone_influence);
			}
			for(uint32_t i = 0; i < uint32_t(obj.influence_starts.size()); i++) {
				auto const range = parse_xac_any_binary<xac_skinning_v3_influence_range>(&start, end, err);
				obj.influence_starts[i] = range.first_influence_index;
				obj.influence_counts[i] = range.num_influences;
			}
			while(size_t(chunk_end - start) >= sizeof(xac_skinning_v3_influence_range)) {
				auto const range = parse_xac_any_binary<xac_skinning_v3_influence_range>(&start, chunk_end, err);
				obj.influence_starts.push_back(range.first_influence_index);
				obj.influence_counts.push_back(range.num_influences);
			}
		} else {
			err.accumulated_errors += "Visual mesh not defined for \"" + node.name + "\" (" + err.file_name + ")\n";
			return start;
		}
	}
	return start;
}

void parse_xac(xac_context& context, const char* start, const char* end, parsers::error_handler& err) {
	const char* file_start = start;
	auto const h = parse_xac_any_binary<xac_header>(&start, end, err);
	if(h.ident[0] != uint8_t('X') || h.ident[1] != uint8_t('A') || h.ident[2] != uint8_t('C') || h.ident[3] != uint8_t(' ')) {
		err.accumulated_errors += "Invalid XAC identifier on " + err.file_name + "\n";
		return;
	}
#ifdef XAC_DEBUG
	std::printf("XacFile-> version %u.%u, totalSize=%u\n", h.major_version, h.minor_version, uint32_t(end - start));
#endif
	while(start < end) {
		auto const ch = parse_xac_any_binary<xac_chunk_header>(&start, end, err);
#ifdef XAC_DEBUG
		std::printf(">>> Id=%u,ChunkVersion=%u(Len=%u)\n", ch.ident, ch.version, ch.len);
#endif
		context.ignore_length = false; // Reset
		const char* expected = start + ch.len;
		switch(xac_chunk_type(ch.ident)) {
		case xac_chunk_type::mesh:
			if(ch.version == 1) {
				start = parse_xac_mesh_v1(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::metadata:
			if(ch.version == 2) {
				start = parse_xac_metadata_v2(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::node:
			if(ch.version == 3) {
				start = parse_xac_node_v3(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::material_layer:
			if(ch.version == 2) {
				start = parse_xac_material_layer_v2(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::material_block:
			if(ch.version == 1) {
				start = parse_xac_material_block_v1(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::material_3:
			if(ch.version == 2) {
				start = parse_xac_material_v2(context, start, end, err);
			} else if(ch.version == 1) {
				start = parse_xac_material_v1(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::node_hierachy:
		{
			if(ch.version == 1) {
				start = parse_xac_node_hierachy_v1(context, start, end, err);
			} else {
				err.accumulated_errors += "unsupported version " + err.file_name + "\n";
			}
			break;
		case xac_chunk_type::skinning:
			if(ch.version == 2 || ch.version == 3) {
				start = parse_xac_skinning(context, start, end, expected, ch.version, err);
			} else {
				err.accumulated_errors += "Unsupported version (" + err.file_name + ")\n";
			}
			break;
		}
		default:
#ifdef XAC_DEBUG
			std::printf("CT,Unknown-(%i)\n", int16_t(ch.ident));
#endif
			err.accumulated_warnings += "Unknown chunk block type " + std::to_string(int32_t(ch.ident)) + " (size " + std::to_string(ch.len) + " @ offset " + std::to_string(uint32_t(start - file_start)) + ") on " + err.file_name + "\n";
			start += ch.len;
			break;
		}
		if(!context.ignore_length && start != expected) {
			err.accumulated_errors += "Incorrect parsing for chunk ident " + std::to_string(int32_t(ch.ident)) + " (difference from expected " + std::to_string(int32_t(expected - start)) + ") on " + err.file_name + "\n";
			start = expected;
		}
	}
#ifdef XAC_DEBUG
	for(const auto& node : context.nodes) {
		std::printf("Node: %s\n", node.name.c_str());
		std::printf("* Meshes: %zu\n", node.meshes.size());
		for(const auto& o : node.meshes) {
			std::printf("\tMesh\n");
			std::printf("\t* vertices: %zu\n", o.vertices.size());
			std::printf("\t* normals: %zu\n", o.normals.size());
			std::printf("\t* texcoords: %zu\n", o.texcoords.size());
		}
	}
	std::printf("Errors:\n%s\n", err.accumulated_errors.c_str());
	std::printf("Warns:\n%s\n", err.accumulated_warnings.c_str());
#endif
}

void finish(xac_context& context) {
	// Post-processing step: bake each node's bind transform into static meshes.
	// XAC nodes are hierarchical.  Applying only a child node's local transform
	// (as the old code did) detaches it from all of its parent bones; that is
	// especially visible on Victoria II's infantry models.  Nodes are emitted
	// parent-first by the XAC parser, so a single forward pass yields their
	// complete bind-space transform without requiring a separate scene graph.
	auto multiply = [](xac_mat4x4 const& lhs, xac_mat4x4 const& rhs) {
		xac_mat4x4 result{};
		for(int row = 0; row < 4; ++row) {
			for(int col = 0; col < 4; ++col) {
				for(int inner = 0; inner < 4; ++inner)
					result.m[row * 4 + col] += lhs.m[row * 4 + inner] * rhs.m[inner * 4 + col];
			}
		}
		return result;
	};

	std::vector<xac_mat4x4> world_transforms(context.nodes.size());
	for(size_t node_index = 0; node_index < context.nodes.size(); ++node_index) {
		auto& node = context.nodes[node_index];
		const emfx::xac_vector4f q = node.rotation;
			const emfx::xac_mat4x4 qm{
				2.f * (q.x * q.x + q.y * q.y) - 1.f, //0 * 4 + 0 = 0
				2.f * (q.y * q.z - q.x * q.w), //0 * 4 + 1 = 1
				2.f * (q.y * q.w + q.x * q.z), //0 * 4 + 2 = 2
				0.f, //0 * 4 + 3 = 3
				2.f * (q.y * q.z + q.x * q.w), //1 * 4 + 0 = 4
				2.f * (q.x * q.x + q.z * q.z) - 1.f, //1 * 4 + 1 = 5
				2.f * (q.z * q.w - q.x * q.y), //1 * 4 + 2 = 6
				0.f, //1 * 4 + 3 = 7
				2.f * (q.y * q.w - q.x * q.z), //2 * 4 + 0 = 8
				2.f * (q.z * q.w + q.x * q.y), //2 * 4 + 1 = 9
				2.f * (q.x * q.x + q.w * q.w) - 1.f, //2 * 4 + 2 = 10
				0.f, //2 * 4 + 3 = 11
			};
			const emfx::xac_mat4x4 local_transform{
				qm.m[0 * 4 + 0] * node.scale.x, //0 * 4 + 0 = 0
				qm.m[0 * 4 + 1] * node.scale.y, //0 * 4 + 1 = 1
				qm.m[0 * 4 + 2] * node.scale.z, //0 * 4 + 2 = 2
				node.position.x, //0 * 4 + 3 = 3
				qm.m[1 * 4 + 0] * node.scale.x, //1 * 4 + 0 = 4
				qm.m[1 * 4 + 1] * node.scale.y, //1 * 4 + 1 = 5
				qm.m[1 * 4 + 2] * node.scale.z, //1 * 4 + 2 = 6
				node.position.y, //1 * 4 + 3 = 7
				qm.m[2 * 4 + 0] * node.scale.x, //2 * 4 + 0 = 8
				qm.m[2 * 4 + 1] * node.scale.y, //2 * 4 + 1 = 9
				qm.m[2 * 4 + 2] * node.scale.z, //2 * 4 + 2 = 10
				node.position.z, //2 * 4 + 3 = 11
				0.f, 0.f, 0.f, 1.f // homogeneous row; required when composing parents
			};
			world_transforms[node_index] = node.parent_id >= 0
				? multiply(world_transforms[size_t(node.parent_id)], local_transform)
				: local_transform;
			auto const& tm = world_transforms[node_index];
		for(auto& o : node.meshes) {
			for(uint32_t i = 0; i < o.vertices.size(); i++) {
				auto const input = o.vertices[i];
				emfx::xac_vector3f v{};
				v.x = tm.m[0 * 4 + 0] * input.x + tm.m[0 * 4 + 1] * input.y + tm.m[0 * 4 + 2] * input.z + tm.m[0 * 4 + 3];
				v.y = tm.m[1 * 4 + 0] * input.x + tm.m[1 * 4 + 1] * input.y + tm.m[1 * 4 + 2] * input.z + tm.m[1 * 4 + 3];
				v.z = tm.m[2 * 4 + 0] * input.x + tm.m[2 * 4 + 1] * input.y + tm.m[2 * 4 + 2] * input.z + tm.m[2 * 4 + 3];
				//v.w = tm.m[3 * 4 + 0] * v.x + tm.m[3 * 4 + 1] * v.y + tm.m[3 * 4 + 2] * v.z + tm.m[3 * 4 + 3] * 1.f;
				o.vertices[i] = v;
			}
		}
	}
}

bool parse_xsm(xsm_context& context, const char* start, const char* end, parsers::error_handler& err) {
	// The game only needs the position and rotation tracks for map units.  The
	// remaining XSM tracks are consumed below so the parser remains aligned.
	if(end - start < 8 || std::memcmp(start, "XSM ", 4) != 0) {
		err.accumulated_errors += "Invalid XSM identifier on " + err.file_name + "\n";
		return false;
	}
	start += 8; // magic, major, minor, endian and padding
	auto read_string = [&](std::string& out) -> bool {
		if(end - start < ptrdiff_t(sizeof(uint32_t))) return false;
		uint32_t length = *reinterpret_cast<uint32_t const*>(start);
		start += sizeof(uint32_t);
		if(length > uint32_t(end - start)) return false;
		out.assign(start, start + length);
		start += length;
		return true;
	};
	auto skip_string = [&]() { std::string ignored; return read_string(ignored); };
	while(end - start >= ptrdiff_t(sizeof(xac_chunk_header))) {
		auto chunk = *reinterpret_cast<xac_chunk_header const*>(start);
		start += sizeof(xac_chunk_header);
		// Victoria II's exported XSMs commonly carry a stale CA chunk length
		// (for example infantry_moving.xsm says 33338 bytes in a 10004-byte
		// file).  Its animation data still runs to EOF, so clamp instead of
		// rejecting the entire motion.
		const char* const chunk_end = chunk.len > uint32_t(end - start) ? end : start + chunk.len;
		if(chunk.ident == 0xc9 && chunk.version == 2) { // metadata
			if(chunk_end - start < 16) return false;
			start += 8; // unused and max acceptable error
			context.fps = *reinterpret_cast<uint32_t const*>(start);
			start += 8; // fps plus exporter version/padding
			for(int i = 0; i < 4 && start < chunk_end; ++i) if(!skip_string()) return false;
		} else if((chunk.ident == 0xca || chunk.ident == 0xc8) && (chunk.version == 1 || chunk.version == 2)) { // bone animation
			// Most Victoria II infantry clips use the packed CA container, but
			// Zulu_Moving.xsm is authored as a sequence of v1 C8 skeletal
			// submotion chunks.  Both encodings serialize the same payload below;
			// only CA prefixes it with a submotion count.
			uint32_t count = 1;
			if(chunk.ident == 0xca) {
				if(chunk_end - start < 4) return false;
				count = *reinterpret_cast<uint32_t const*>(start);
				start += 4;
			}
			for(uint32_t i = 0; i < count; ++i) {
				xsm_submotion motion{};
				uint32_t counts[4]{};
				if(chunk.version == 1) {
					// Victoria II's v1 XSM exporter writes full float quaternions,
					// not the quat16 layout described for later XSM versions. Its
					// packed CA records include fMaxError, while its standalone C8
					// records omit that trailing float (128 rather than 132 bytes).
					auto const header_size = chunk.ident == 0xc8 ? 128 : 132;
					if(chunk_end - start < header_size) return false;
					std::memcpy(&motion.pose_rotation, start, sizeof(xac_vector4f)); start += sizeof(xac_vector4f);
					std::memcpy(&motion.bind_rotation, start, sizeof(xac_vector4f)); start += sizeof(xac_vector4f);
					std::memcpy(&motion.pose_scale_rotation, start, sizeof(xac_vector4f)); start += sizeof(xac_vector4f);
					std::memcpy(&motion.bind_scale_rotation, start, sizeof(xac_vector4f)); start += sizeof(xac_vector4f);
					std::memcpy(&motion.pose_position, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.pose_scale, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.bind_position, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.bind_scale, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(counts, start, sizeof(counts)); start += sizeof(counts);
					if(chunk.ident != 0xc8) start += sizeof(float);
				} else {
					if(chunk_end - start < 100) return false;
					xsm_quat16 q{};
					std::memcpy(&q, start, sizeof(q)); start += sizeof(q); motion.pose_rotation = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					std::memcpy(&q, start, sizeof(q)); start += sizeof(q); motion.bind_rotation = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					std::memcpy(&q, start, sizeof(q)); start += sizeof(q); motion.pose_scale_rotation = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					std::memcpy(&q, start, sizeof(q)); start += sizeof(q); motion.bind_scale_rotation = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					std::memcpy(&motion.pose_position, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.pose_scale, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.bind_position, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(&motion.bind_scale, start, sizeof(xac_vector3f)); start += sizeof(xac_vector3f);
					std::memcpy(counts, start, sizeof(counts)); start += sizeof(counts);
					start += sizeof(float);
				}
				if(!read_string(motion.node_name)) return false;
				for(uint32_t k = 0; k < counts[0]; ++k) {
					if(chunk_end - start < ptrdiff_t(sizeof(xac_vector3f) + sizeof(float))) return false;
					xsm_position_key key{}; std::memcpy(&key.value, start, sizeof(key.value)); start += sizeof(key.value);
					std::memcpy(&key.time, start, sizeof(key.time)); start += sizeof(key.time);
					motion.position_keys.push_back(key); context.duration = std::max(context.duration, key.time);
				}
				for(uint32_t k = 0; k < counts[1]; ++k) {
					if(chunk.version == 1) {
						if(chunk_end - start < ptrdiff_t(sizeof(xac_vector4f) + sizeof(float))) return false;
						xsm_rotation_key key{}; std::memcpy(&key.value, start, sizeof(key.value)); start += sizeof(key.value);
						std::memcpy(&key.time, start, sizeof(key.time)); start += sizeof(key.time);
						motion.rotation_keys.push_back(key); context.duration = std::max(context.duration, key.time);
						continue;
					}
					if(chunk_end - start < ptrdiff_t(sizeof(xsm_quat16) + sizeof(float))) return false;
					xsm_quat16 q{}; std::memcpy(&q, start, sizeof(q)); start += sizeof(q);
					xsm_rotation_key key{}; key.value = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					std::memcpy(&key.time, start, sizeof(key.time)); start += sizeof(key.time);
					motion.rotation_keys.push_back(key); context.duration = std::max(context.duration, key.time);
				}
				for(uint32_t k = 0; k < counts[2]; ++k) {
					if(chunk_end - start < ptrdiff_t(sizeof(xac_vector3f) + sizeof(float))) return false;
					xsm_position_key key{}; std::memcpy(&key.value, start, sizeof(key.value)); start += sizeof(key.value);
					std::memcpy(&key.time, start, sizeof(key.time)); start += sizeof(key.time);
					motion.scale_keys.push_back(key); context.duration = std::max(context.duration, key.time);
				}
				for(uint32_t k = 0; k < counts[3]; ++k) {
					xsm_rotation_key key{};
					if(chunk.version == 1) {
						if(chunk_end - start < ptrdiff_t(sizeof(xac_vector4f) + sizeof(float))) return false;
						std::memcpy(&key.value, start, sizeof(key.value)); start += sizeof(key.value);
					} else {
						if(chunk_end - start < ptrdiff_t(sizeof(xsm_quat16) + sizeof(float))) return false;
						xsm_quat16 q{}; std::memcpy(&q, start, sizeof(q)); start += sizeof(q);
						key.value = { float(q.x) / 32767.f, float(q.y) / 32767.f, float(q.z) / 32767.f, float(q.w) / 32767.f };
					}
					std::memcpy(&key.time, start, sizeof(key.time)); start += sizeof(key.time);
					motion.scale_rotation_keys.push_back(key); context.duration = std::max(context.duration, key.time);
				}
				context.submotions.push_back(std::move(motion));
			}
		}
		start = chunk_end;
	}
	return !context.submotions.empty();
}

void sample_xsm_pose(xsm_context const& context, float time, std::vector<xsm_sampled_submotion>& out) {
	out.clear();
	out.reserve(context.submotions.size());
	if(context.duration > 0.f) {
		time = std::fmod(std::max(0.f, time), context.duration);
	}
	auto sample_position = [time](xac_vector3f fallback, std::vector<xsm_position_key> const& keys) {
		if(keys.empty()) return fallback;
		if(time <= keys.front().time) return keys.front().value;
		for(size_t i = 1; i < keys.size(); ++i) {
			if(time <= keys[i].time) {
				auto const& a = keys[i - 1];
				auto const& b = keys[i];
				float const span = b.time - a.time;
				float const t = span > 0.f ? (time - a.time) / span : 0.f;
				return xac_vector3f{ a.value.x + (b.value.x - a.value.x) * t, a.value.y + (b.value.y - a.value.y) * t, a.value.z + (b.value.z - a.value.z) * t };
			}
		}
		return keys.back().value;
	};
	auto sample_rotation = [time](xac_vector4f fallback, std::vector<xsm_rotation_key> const& keys) {
		if(keys.empty()) return fallback;
		if(time <= keys.front().time) return keys.front().value;
		for(size_t i = 1; i < keys.size(); ++i) {
			if(time <= keys[i].time) {
				auto a = keys[i - 1].value;
				auto b = keys[i].value;
				if(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.f) { b.x = -b.x; b.y = -b.y; b.z = -b.z; b.w = -b.w; }
				float const span = keys[i].time - keys[i - 1].time;
				float const t = span > 0.f ? (time - keys[i - 1].time) / span : 0.f;
				xac_vector4f q{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
				float const length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
				return length > 0.f ? xac_vector4f{ q.x / length, q.y / length, q.z / length, q.w / length } : fallback;
			}
		}
		return keys.back().value;
	};
	for(auto const& motion : context.submotions) {
		out.push_back(xsm_sampled_submotion{ motion.node_name,
			sample_position(motion.pose_position, motion.position_keys),
			sample_rotation(motion.pose_rotation, motion.rotation_keys),
			sample_position(motion.pose_scale, motion.scale_keys),
			sample_rotation(motion.pose_scale_rotation, motion.scale_rotation_keys) });
	}
}

void compose_xsm_global_pose(xac_context const& actor, std::vector<xsm_sampled_submotion> const& sampled,
		std::vector<xac_mat4x4>& out) {
	std::unordered_map<std::string, xsm_sampled_submotion const*> by_name;
	for(auto const& pose : sampled)
		by_name.emplace(pose.node_name, &pose);
	auto multiply = [](xac_mat4x4 const& a, xac_mat4x4 const& b) {
		xac_mat4x4 result{};
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row)
				for(int inner = 0; inner < 4; ++inner)
					result.m[column * 4 + row] += a.m[inner * 4 + row] * b.m[column * 4 + inner];
		return result;
	};
	auto local_matrix = [](xac_vector3f p, xac_vector4f q, xac_vector3f s) {
		// Victoria II's XAC and XSM files both serialize quaternions as
		// (x, y, z, w): real identity nodes are (0, 0, 0, 1).  This is the
		// ordinary rotation matrix for that order, column-major for GLSL.
		// It intentionally differs from finish(), whose w-first reading turns
		// an identity node into a half turn about Z; skinned geometry never
		// goes through finish() and gets that half turn from
		// xac_skinning_to_map_space instead.
		float const length = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
		if(length > 0.f) { q.x /= length; q.y /= length; q.z /= length; q.w /= length; }
		xac_mat4x4 m{};
		float const xx=q.x*q.x, yy=q.y*q.y, zz=q.z*q.z, xy=q.x*q.y, xz=q.x*q.z, yz=q.y*q.z;
		float const xw=q.x*q.w, yw=q.y*q.w, zw=q.z*q.w;
		m.m[0]=(1.f-2.f*(yy+zz))*s.x; m.m[1]=(2.f*(xy+zw))*s.x; m.m[2]=(2.f*(xz-yw))*s.x;
		m.m[4]=(2.f*(xy-zw))*s.y; m.m[5]=(1.f-2.f*(xx+zz))*s.y; m.m[6]=(2.f*(yz+xw))*s.y;
		m.m[8]=(2.f*(xz+yw))*s.z; m.m[9]=(2.f*(yz-xw))*s.z; m.m[10]=(1.f-2.f*(xx+yy))*s.z;
		m.m[12]=p.x; m.m[13]=p.y; m.m[14]=p.z; m.m[15]=1.f;
		return m;
	};
	out.resize(actor.nodes.size());
	std::vector<xac_vector3f> local_scales(actor.compensate_scale ? actor.nodes.size() : size_t(0));
	for(size_t i = 0; i < actor.nodes.size(); ++i) {
		auto const& node = actor.nodes[i];
		auto position = node.position;
		auto rotation = node.rotation;
		auto scale = node.scale;
		if(auto const found = by_name.find(node.name); found != by_name.end()) {
			position = found->second->position;
			// The XSM v1 values are serialized in the same component order as
			// the XAC node transform.  `local_matrix` already performs the one
			// established XAC-to-GLSL conversion; reordering here applied that
			// conversion a second time and tore the sampled pose apart.
			rotation = found->second->rotation;
			scale = found->second->scale;
		}
		auto local = local_matrix(position, rotation, scale);
		if(actor.compensate_scale) {
			// Undo the parent's scale on the child's axes but not on its offset.
			local_scales[i] = scale;
			if(node.parent_id >= 0 && size_t(node.parent_id) < i) {
				auto const& ps = local_scales[size_t(node.parent_id)];
				float const inverse[3] = { ps.x != 0.f ? 1.f / ps.x : 1.f, ps.y != 0.f ? 1.f / ps.y : 1.f, ps.z != 0.f ? 1.f / ps.z : 1.f };
				for(int column = 0; column < 3; ++column)
					for(int row = 0; row < 3; ++row)
						local.m[column * 4 + row] *= inverse[row];
			}
		}
		// Column vectors: the hierarchy composes parent * local.
		out[i] = node.parent_id >= 0 && size_t(node.parent_id) < i ? multiply(out[size_t(node.parent_id)], local) : local;
	}
}

void compose_xsm_skinning_palette(xac_context const& actor, std::vector<xsm_sampled_submotion> const& sampled,
		std::vector<xac_mat4x4>& out) {
	std::vector<xac_mat4x4> bind_pose;
	std::vector<xac_mat4x4> animated_pose;
	compose_xsm_global_pose(actor, {}, bind_pose);
	compose_xsm_global_pose(actor, sampled, animated_pose);
	out.resize(actor.nodes.size());
	for(size_t i = 0; i < actor.nodes.size(); ++i) {
		glm::mat4 bind{};
		glm::mat4 animated{};
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row) {
				bind[column][row] = bind_pose[i].m[column * 4 + row];
				animated[column][row] = animated_pose[i].m[column * 4 + row];
			}
		// glsl's inverse has no reliable failure signal. Reject non-invertible
		// authored bind transforms before producing a palette entry.
		if(std::abs(glm::determinant(bind)) < 0.000001f) {
			for(int column = 0; column < 4; ++column)
				for(int row = 0; row < 4; ++row)
					out[i].m[column * 4 + row] = column == row ? 1.f : 0.f;
			continue;
		}
		auto const skin = animated * glm::inverse(bind);
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row)
				out[i].m[column * 4 + row] = skin[column][row];
	}
}

bool detect_scale_compensation(xac_context const& actor) {
	auto is_scaled = [](xac_pp_actor_node const& node) {
		return std::abs(node.scale.x - 1.f) > 0.02f || std::abs(node.scale.y - 1.f) > 0.02f || std::abs(node.scale.z - 1.f) > 0.02f;
	};
	bool scaled_parent = false;
	for(auto const& node : actor.nodes)
		if(node.parent_id >= 0 && size_t(node.parent_id) < actor.nodes.size() && is_scaled(actor.nodes[size_t(node.parent_id)]))
			scaled_parent = true;
	if(!scaled_parent) return false;
	auto trial = actor;
	float average[2] = { 0.f, 0.f };
	for(int rule = 0; rule < 2; ++rule) {
		trial.compensate_scale = rule == 1;
		std::vector<xac_mat4x4> globals;
		compose_xsm_global_pose(trial, {}, globals);
		std::vector<float> nearest(actor.nodes.size(), -1.f);
		for(size_t node_index = 0; node_index < actor.nodes.size(); ++node_index) {
			for(auto const& mesh : actor.nodes[node_index].meshes) {
				if(mesh.influences.empty()) continue;
				for(size_t vi = 0; vi < mesh.vertices.size(); ++vi) {
					auto const skin = extract_xac_vertex_skinning(mesh, vi, actor.nodes.size(), uint32_t(node_index));
					if(skin.weights.x < 0.4f) continue;
					auto const bone = size_t(skin.bone_ids[0]);
					auto const& v = mesh.vertices[vi];
					auto const& m = globals[bone].m;
					float const distance = std::sqrt((v.x - m[12]) * (v.x - m[12]) + (v.y - m[13]) * (v.y - m[13]) + (v.z - m[14]) * (v.z - m[14]));
					if(nearest[bone] < 0.f || distance < nearest[bone]) nearest[bone] = distance;
				}
			}
		}
		int count = 0;
		for(float distance : nearest)
			if(distance >= 0.f) {
				average[rule] += distance;
				++count;
			}
		if(count == 0) return false;
		average[rule] /= float(count);
	}
	return average[1] < average[0] * 0.5f;
}

xac_vector3f xac_point_to_map_space(xac_vector3f p, float scale) {
	return xac_vector3f{ p.x * scale, -p.y * scale, p.z * scale };
}

void xac_skinning_to_map_space(std::vector<xac_mat4x4> const& palette, float scale, std::vector<xac_mat4x4>& out) {
	float const sign[3] = { 1.f, -1.f, 1.f };
	out = palette;
	for(auto& matrix : out) {
		for(int column = 0; column < 3; ++column)
			for(int row = 0; row < 3; ++row)
				matrix.m[column * 4 + row] *= sign[column] * sign[row];
		for(int row = 0; row < 3; ++row)
			matrix.m[12 + row] *= sign[row] * scale;
	}
}

bool compose_xsm_attachment_palette(xac_context const& parent_actor,
		std::vector<xac_mat4x4> const& parent_skinning_palette, std::string const& parent_node_name,
		size_t attachment_bone_count, std::vector<xac_mat4x4>& out) {
	if(attachment_bone_count == 0 || parent_actor.nodes.size() != parent_skinning_palette.size()) return false;
	auto const node = std::find_if(parent_actor.nodes.begin(), parent_actor.nodes.end(), [&](auto const& candidate) {
		return candidate.name == parent_node_name;
	});
	if(node == parent_actor.nodes.end()) return false;
	auto const node_index = size_t(node - parent_actor.nodes.begin());
	std::vector<xac_mat4x4> parent_bind;
	compose_xsm_global_pose(parent_actor, {}, parent_bind);
	if(node_index >= parent_bind.size()) return false;
	auto multiply = [](xac_mat4x4 const& a, xac_mat4x4 const& b) {
		xac_mat4x4 result{};
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row)
				for(int inner = 0; inner < 4; ++inner)
					result.m[column * 4 + row] += a.m[inner * 4 + row] * b.m[column * 4 + inner];
		return result;
	};
	auto const global = multiply(parent_skinning_palette[node_index], parent_bind[node_index]);
	for(float value : global.m)
		if(!std::isfinite(value)) return false;
	out.assign(attachment_bone_count, global);
	return true;
}

void compose_xsm_retargeted_skinning_palette(xac_context const& actor, xsm_context const& motion,
		std::vector<xsm_sampled_submotion> const& sampled, std::vector<xac_mat4x4>& out) {
	std::vector<xsm_sampled_submotion> clip_bind;
	clip_bind.reserve(motion.submotions.size());
	for(auto const& track : motion.submotions)
		clip_bind.push_back({ track.node_name, track.bind_position, track.bind_rotation,
			track.bind_scale, track.bind_scale_rotation });

	std::vector<xac_mat4x4> actor_bind;
	std::vector<xac_mat4x4> motion_bind;
	std::vector<xac_mat4x4> motion_sample;
	compose_xsm_global_pose(actor, {}, actor_bind);
	compose_xsm_global_pose(actor, clip_bind, motion_bind);
	compose_xsm_global_pose(actor, sampled, motion_sample);
	out.resize(actor.nodes.size());
	for(size_t i = 0; i < actor.nodes.size(); ++i) {
		glm::mat4 actor_matrix{};
		glm::mat4 bind_matrix{};
		glm::mat4 sampled_matrix{};
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row) {
				actor_matrix[column][row] = actor_bind[i].m[column * 4 + row];
				bind_matrix[column][row] = motion_bind[i].m[column * 4 + row];
				sampled_matrix[column][row] = motion_sample[i].m[column * 4 + row];
			}
		if(std::abs(glm::determinant(actor_matrix)) < 0.000001f || std::abs(glm::determinant(bind_matrix)) < 0.000001f) {
			for(int column = 0; column < 4; ++column)
				for(int row = 0; row < 4; ++row)
					out[i].m[column * 4 + row] = column == row ? 1.f : 0.f;
			continue;
		}
		auto const skin = actor_matrix * glm::inverse(bind_matrix) * sampled_matrix * glm::inverse(actor_matrix);
		for(int column = 0; column < 4; ++column)
			for(int row = 0; row < 4; ++row)
				out[i].m[column * 4 + row] = skin[column][row];
	}
}

xac_vertex_skinning extract_xac_vertex_skinning(xac_pp_actor_mesh const& mesh, size_t vertex_index, size_t bone_count, uint32_t fallback_bone) {
	xac_vertex_skinning result{};
	// Rigid visual meshes (rifles, helmets, and other attachments) legitimately
	// have no per-vertex influences. They must follow their owning XAC node, not
	// an unrelated root bone. Clamp the supplied owner for malformed assets too.
	if(bone_count == 0) return result;
	fallback_bone = std::min(fallback_bone, uint32_t(bone_count - 1));
	result.bone_ids = { fallback_bone, 0, 0, 0 };
	// Influence ranges are shared between vertices: the mesh's type 5 attribute
	// maps each vertex to its range.  Using the vertex number itself bound
	// nearly every vertex of the original infantry to an unrelated bone.
	auto range_index = vertex_index;
	if(!mesh.influence_indices.empty()) {
		if(vertex_index >= mesh.influence_indices.size()) return result;
		range_index = size_t(mesh.influence_indices[vertex_index]);
	}
	if(range_index >= mesh.influence_starts.size() || range_index >= mesh.influence_counts.size())
		return result;
	auto const first = size_t(mesh.influence_starts[range_index]);
	auto const count = size_t(mesh.influence_counts[range_index]);
	if(first >= mesh.influences.size() || count == 0)
		return result;
	std::array<xac_pp_bone_influence, 4> strongest{};
	for(auto& entry : strongest)
		entry.bone_id = -1;
	for(size_t offset = 0; offset < count && first + offset < mesh.influences.size(); ++offset) {
		auto const influence = mesh.influences[first + offset];
		if(influence.bone_id < 0 || size_t(influence.bone_id) >= bone_count || influence.weight <= 0.f)
			continue;
		for(size_t slot = 0; slot < strongest.size(); ++slot) {
			if(strongest[slot].bone_id < 0 || influence.weight > strongest[slot].weight) {
				for(size_t move = strongest.size() - 1; move > slot; --move)
					strongest[move] = strongest[move - 1];
				strongest[slot] = influence;
				break;
			}
		}
	}
	float total = 0.f;
	for(auto const& influence : strongest)
		if(influence.bone_id >= 0)
			total += influence.weight;
	if(total <= 0.f)
		return result;
	result.weights = { 0.f, 0.f, 0.f, 0.f };
	for(size_t slot = 0; slot < strongest.size(); ++slot) {
		if(strongest[slot].bone_id < 0)
			continue;
		result.bone_ids[slot] = uint32_t(strongest[slot].bone_id);
		(&result.weights.x)[slot] = strongest[slot].weight / total;
	}
	return result;
}
}
