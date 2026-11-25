in float map_turn;
in vec3 tex_coord;
in float opacity;
in float text_size;
out vec4 frag_color;

uniform float is_black;
uniform float gamma;
uniform float label_fade; // 0 hides the country names

uniform sampler2D texture_sampler;

vec4 gamma_correct(vec4 colour) {
	return vec4(pow(colour.rgb, vec3(1.f / gamma)), colour.a);
}

void main() {
	if(abs(map_turn - floor(map_turn + 0.5f)) > 0.0005f)
		discard; // would be drawn across the whole screen
	float border_size = 0.022f;
	vec3 inner_color = vec3(1.0 - is_black, 1.0 - is_black, 1.0 - is_black);
	vec3 outer_color = vec3(0.27 * is_black, 0.27 * is_black, 0.27 * is_black);
    
    outer_color = mix(inner_color, outer_color, text_size * 40.f);
	
	vec4 color_in = texture(texture_sampler, vec2(tex_coord.rg));
	if(tex_coord.b < -0.5f) {
		// Bitmap map font: coverage is in the alpha channel, as in maptext.fx.
		frag_color = gamma_correct(vec4(inner_color, color_in.a * opacity * label_fade));
		return;
	}
	if(color_in.r > 0.5) {
		frag_color = vec4(inner_color, 1.0f);
	} else if(color_in.r > 0.495) {
		frag_color = vec4(mix(inner_color, outer_color,  1.0f - (color_in.r - 0.5f) * 200.0f), 1.0f);
	} else {
		float t = max(0.0f, color_in.r * 16.0f - 7.0f);
		frag_color = vec4(outer_color, pow(t, 5.f));
	}

	frag_color.a *= opacity * label_fade;
	frag_color = gamma_correct(frag_color);
}
