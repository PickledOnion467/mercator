in float map_turn;
in vec2 tex_coord;
in float fold_tilt;
in float fold_time;
in float is_flag_cloth;
out vec4 frag_color;

uniform float gamma;

uniform sampler2D diffuse_texture;
uniform sampler2D fold_normals; // the flag material's authored normal map

vec4 gamma_correct(vec4 colour) {
	return vec4(pow(colour.rgb, vec3(1.f / gamma)), colour.a);
}

void main() {
	if(abs(map_turn - floor(map_turn + 0.5f)) > 0.0005f)
		discard; // would be drawn across the whole screen
	vec4 out_color = texture(diffuse_texture, tex_coord);
	// Several Victoria II model sheets contain fully transparent black padding.
	// Without an alpha test those texels become opaque black polygons on map models.
	if(out_color.a < 0.02f)
		discard;
	if(is_flag_cloth > 0.5f) {
		// Lit from the pole side: folds turned towards it stay bright.
		// The original clips wave once every 3.33 s, from the pole to the free end
		// and about twice as strongly there. The fold map is widened to two bands
		// and travels with that wave, two bands per wave, instead of staying put.
		vec2 moving = vec2((tex_coord.x - 0.3f * fold_time) * 0.4f, tex_coord.y);
		float fold = (texture(fold_normals, moving).r * 2.f - 1.f) * mix(0.35f, 1.f, tex_coord.x);
		out_color.rgb *= clamp(0.85f - 0.45f * fold - 0.6f * fold_tilt, 0.42f, 1.f);
	}
	frag_color = gamma_correct(out_color);
}
