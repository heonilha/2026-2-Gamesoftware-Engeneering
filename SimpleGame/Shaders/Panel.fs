#version 330

in vec2 v_Pos;

uniform vec4 u_Rect;        // x, y, w, h in pixels
uniform float u_Radius;
uniform vec4 u_Fill0;       // top color (straight alpha)
uniform vec4 u_Fill1;       // bottom color
uniform vec4 u_Border;
uniform float u_BorderWidth;
uniform vec4 u_Shadow;
uniform float u_ShadowSize;
uniform float u_ShadowOffset;
uniform float u_Highlight;
uniform float u_Opacity;
uniform float u_InverseShadow;

layout(location = 0) out vec4 FragColor;

float sdRoundBox(vec2 p, vec2 b, float r)
{
	vec2 q = abs(p) - b + vec2(r);
	return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main()
{
	vec2 hs = u_Rect.zw * 0.5;
	vec2 c = u_Rect.xy + hs;
	float r = min(u_Radius, min(hs.x, hs.y));
	float d = sdRoundBox(v_Pos - c, hs, r);
	float inside = 1.0 - smoothstep(-0.7, 0.7, d);

	float t = clamp((v_Pos.y - u_Rect.y) / max(u_Rect.w, 1.0), 0.0, 1.0);
	vec4 fill = mix(u_Fill0, u_Fill1, t);
	vec4 res = vec4(fill.rgb * fill.a, fill.a) * inside;

	if (u_Highlight > 0.0)
	{
		float band = (1.0 - smoothstep(0.0, 1.4, abs(d + u_BorderWidth + 1.6))) * (1.0 - smoothstep(0.0, 0.4, t));
		res.rgb += vec3(band * u_Highlight * inside);
	}

	if (u_BorderWidth > 0.0)
	{
		float ring = 1.0 - smoothstep(-0.7, 0.7, abs(d + u_BorderWidth * 0.5) - u_BorderWidth * 0.5);
		vec4 b = vec4(u_Border.rgb * u_Border.a, u_Border.a) * ring;
		res = b + res * (1.0 - b.a);
	}

	if (u_Shadow.a > 0.0)
	{
		float ds = sdRoundBox(v_Pos - c - vec2(0.0, u_ShadowOffset), hs, r);
		float edge = smoothstep(-u_ShadowSize, u_ShadowSize, ds);
		float s = (u_InverseShadow > 0.5 ? edge : 1.0 - edge) * u_Shadow.a;
		res = res + vec4(u_Shadow.rgb * s, s) * (1.0 - res.a);
	}

	FragColor = res * u_Opacity;
}
