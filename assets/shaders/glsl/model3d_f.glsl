in float map_turn;
in vec2 tex_coord;
out vec4 frag_color;

uniform float gamma;

uniform sampler2D diffuse_texture;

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
	frag_color = gamma_correct(out_color);
}
