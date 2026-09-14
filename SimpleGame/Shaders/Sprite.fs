#version 330

in vec2 v_UV;
in vec4 v_Color;
in vec4 v_Fx;

uniform sampler2D u_Tex;
uniform sampler2D u_Noise;
uniform vec2 u_TexelSize;

layout(location = 0) out vec4 FragColor;

void main()
{
	// Textures are premultiplied alpha.
	vec4 t = texture(u_Tex, v_UV);

	if (v_Fx.z > 0.0)
	{
		// elite aura: glow wherever a neighbour texel is solid but this one is not
		float n = 0.0;
		for (int i = 0; i < 8; ++i)
		{
			float ang = float(i) * 0.785398;
			n = max(n, texture(u_Tex, v_UV + vec2(cos(ang), sin(ang)) * u_TexelSize * 2.5).a);
		}
		float glow = clamp(n - t.a, 0.0, 1.0) * v_Fx.z;
		vec3 gc = vec3(1.0, 0.84, 0.38);
		t = vec4(t.rgb + gc * glow, t.a + glow * (1.0 - t.a));
	}

	vec3 rgb = t.rgb * v_Color.rgb;

	if (v_Fx.x > 0.0)
	{
		vec3 fc = mix(vec3(1.0, 1.0, 1.0), vec3(1.0, 0.28, 0.24), v_Fx.w);
		rgb = mix(rgb, fc * t.a, v_Fx.x);
	}

	float alpha = t.a;
	if (v_Fx.y > 0.0)
	{
		float n = texture(u_Noise, v_UV * 23.0).r * 0.65 + texture(u_Noise, v_UV * 67.0).g * 0.35;
		float th = v_Fx.y * 1.15 - 0.05;
		float keep = smoothstep(th, th + 0.03, n);
		float edge = (1.0 - smoothstep(th, th + 0.12, n)) * keep;
		rgb = rgb * keep + vec3(1.0, 0.62, 0.25) * edge * t.a * 1.4;
		alpha *= keep;
		rgb = min(rgb, vec3(alpha + edge * t.a));
	}

	FragColor = vec4(rgb, alpha) * v_Color.a;
}
