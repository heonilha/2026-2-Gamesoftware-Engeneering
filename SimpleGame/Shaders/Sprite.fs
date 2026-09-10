#version 330

in vec2 v_UV;
in vec4 v_Color;

uniform sampler2D u_Tex;

layout(location = 0) out vec4 FragColor;

void main()
{
	// Textures are premultiplied; tint rgb, then scale everything by the tint's alpha.
	vec4 t = texture(u_Tex, v_UV);
	FragColor = vec4(t.rgb * v_Color.rgb, t.a) * v_Color.a;
}
