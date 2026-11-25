// Infantry-only skinning variant of model3d_v.glsl.  It deliberately shares
// the map placement and projection contract with the static model shader.
layout (location = 0) in vec3 vertex_position;
layout (location = 1) in vec2 normal_direction;
layout (location = 2) in vec2 texture_coord;
layout (location = 3) in uvec4 bone_indices;
layout (location = 4) in vec4 bone_weights;

out float map_turn; // how often the map has been gone round; differs within a shape that crosses the far side
out vec2 tex_coord;
out float fold_tilt;
out float fold_time;
out float is_flag_cloth;

uniform vec2 offset;
uniform float aspect_ratio;
uniform float zoom;
uniform vec2 map_size;
uniform float time;
uniform mat3 rotation;
uniform vec2 model_offset;
uniform float target_facing;
uniform float target_topview_fixup;
uniform uint subroutines_index;
uniform mat4 bone_palette[64];
uniform int skinning_debug_mode;

vec4 globe_coords(vec3 world_pos) {
    vec3 new_world_pos;
    float angle_x = 2 * world_pos.x * PI;
    new_world_pos.x = cos(angle_x);
    new_world_pos.y = sin(angle_x);
    float angle_y = world_pos.z * PI;
    new_world_pos.x *= sin(angle_y);
    new_world_pos.y *= sin(angle_y);
    new_world_pos.z = cos(angle_y);
    new_world_pos = rotation * new_world_pos;
    new_world_pos /= PI;
    new_world_pos *= (1 + world_pos.y);
    new_world_pos.y *= 0.02;
    new_world_pos.xz *= -1;
    new_world_pos.xyz += 0.5;
    return vec4((2.f * new_world_pos.x - 1.f) / aspect_ratio * zoom,
        (2.f * new_world_pos.z - 1.f) * zoom, (2.f * new_world_pos.y - 1.f), 1.0);
}

vec4 flat_coords(vec3 world_pos) {
    world_pos -= vec3(offset.x, 0.f, -offset.y);
    map_turn = floor(world_pos.x);
	world_pos.x = mod(world_pos.x, 1.0f);
    return vec4((+2.f * world_pos.x - 1.f) * zoom / aspect_ratio * map_size.x / map_size.y,
        (+2.f * world_pos.z - 1.f) * zoom, (-2.f * world_pos.y), 1.0f);
}

vec4 calc_gl_position(vec3 world_pos) {
    switch(int(subroutines_index)) {
    case 0: return globe_coords(world_pos);
    case 2: return flat_coords(world_pos);
    default: break;
    }
    return vec4(0.f);
}

vec3 rotate_target(vec3 v) {
    vec3 k = vec3(0.f, 1.f, 0.f);
    float cos_theta = cos(target_facing - M_PI / 2.f);
    float sin_theta = sin(target_facing - M_PI / 2.f);
    return (v * cos_theta) + (cross(k, v) * sin_theta) + (k * dot(k, v)) * (1.f - cos_theta);
}

vec3 rotate_skew(vec3 v) {
    vec3 k = vec3(1.f, 0.f, 0.f);
    float cos_theta = cos(target_topview_fixup);
    float sin_theta = sin(target_topview_fixup);
    return (v * cos_theta) + (cross(k, v) * sin_theta) + (k * dot(k, v)) * (1.f - cos_theta);
}

void main() {
	map_turn = 0.f;
    // CPU validation clamps every index to the palette range.  The explicit
    // conversion retains GL 1.40 compatibility used by the engine shaders.
    vec3 world_pos;
    if(skinning_debug_mode == 1) {
        world_pos = vertex_position;
    } else if(skinning_debug_mode == 2) {
        world_pos = vertex_position * (bone_weights.x + bone_weights.y + bone_weights.z + bone_weights.w);
    } else {
        mat4 skin = bone_palette[int(bone_indices.x)] * bone_weights.x
            + bone_palette[int(bone_indices.y)] * bone_weights.y
            + bone_palette[int(bone_indices.z)] * bone_weights.z
            + bone_palette[int(bone_indices.w)] * bone_weights.w;
        world_pos = (skin * vec4(vertex_position, 1.f)).xyz;
    }
    float vertical_factor = ((map_size.x + map_size.y) / 3.f);
    float height_scale = map_size.x / 2.f;
    world_pos = rotate_skew(rotate_target(world_pos));
    world_pos /= vec3(map_size.x, height_scale, vertical_factor);
    world_pos += vec3(model_offset.x / map_size.x, 0.f, model_offset.y / map_size.y);
    gl_Position = calc_gl_position(world_pos);
    tex_coord = texture_coord;
    fold_tilt = 0.f;
    fold_time = time;
    is_flag_cloth = 0.f;
    if(skinning_debug_mode == 3) {
        // National flag cloth. Only the normal's X and Y are stored; the cloth
        // faces -Z, and map space flips Y. The skinned normal gives the sway.
        vec3 n = vec3(normal_direction.x, -normal_direction.y,
            -sqrt(max(0.f, 1.f - dot(normal_direction, normal_direction))));
        mat3 turn = mat3(bone_palette[int(bone_indices.x)]) * bone_weights.x
            + mat3(bone_palette[int(bone_indices.y)]) * bone_weights.y
            + mat3(bone_palette[int(bone_indices.z)]) * bone_weights.z
            + mat3(bone_palette[int(bone_indices.w)]) * bone_weights.w;
        n = normalize(turn * n);
        fold_tilt = n.x;
        is_flag_cloth = 1.f;
    }
}
