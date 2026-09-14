#version 330

// Procedural effects drawn on a screen quad. Ground-plane effects (ring, slash, telegraphs)
// get a quad whose height is half its width, so the unit circle in local space is the
// correct isometric ellipse and angles match world directions.

in vec2 v_Pos;

uniform vec4 u_Rect;       // center x, center y, half width, half height
uniform int u_Type;
uniform vec4 u_Color;
uniform vec4 u_Color2;
uniform vec4 u_Params;
uniform float u_Additive;
uniform float u_Time;
uniform sampler2D u_Noise;

layout(location = 0) out vec4 FragColor;

const float PI = 3.14159265;

float fxNoise(vec2 p) { return texture(u_Noise, p).r; }

vec4 emit(vec3 rgb, float a)
{
	a = clamp(a, 0.0, 1.0);
	return vec4(rgb * a, a * (1.0 - u_Additive));
}

void main()
{
	vec2 p = (v_Pos - u_Rect.xy) / u_Rect.zw;   // -1..1
	float r = length(p);
	vec4 outc = vec4(0.0);

	if (u_Type == 0) // glow
	{
		float a = pow(max(0.0, 1.0 - r), 2.2);
		outc = emit(mix(u_Color2.rgb, u_Color.rgb, a), a * u_Color.a);
	}
	else if (u_Type == 1) // ring shockwave
	{
		float radius = u_Params.x;
		float thick = max(u_Params.y, 0.01);
		float wob = (fxNoise(vec2(atan(p.y, p.x) * 0.3, u_Time * 0.2)) - 0.5) * 0.06;
		float d = abs(r - radius + wob);
		float a = pow(max(0.0, 1.0 - d / thick), 2.0);
		float inner = (1.0 - smoothstep(0.0, radius, r)) * 0.25 * (1.0 - radius);
		outc = emit(mix(u_Color2.rgb, u_Color.rgb, a), (a + inner) * u_Color.a);
	}
	else if (u_Type == 2) // sword slash arc
	{
		float dirAng = u_Params.x;
		float progress = u_Params.y;
		float halfArc = u_Params.z;
		float ang = atan(p.y, p.x) - dirAng;
		ang = mod(ang + PI, 2.0 * PI) - PI;        // -PI..PI, 0 = facing direction
		float along = (ang + halfArc) / (2.0 * halfArc); // 0 at the start of the swing, 1 at the end
		float head = progress * 1.25;
		float trail = 0.55;
		float t = clamp((along - (head - trail)) / trail, 0.0, 1.0) * step(along, head) * step(0.0, along) * step(along, 1.0);
		float band = smoothstep(0.42, 0.62, r) * (1.0 - smoothstep(0.9, 1.0, r));
		float core = smoothstep(0.74, 0.86, r) * (1.0 - smoothstep(0.9, 0.97, r));
		float fade = 1.0 - smoothstep(0.75, 1.0, progress);
		float n = fxNoise(p * 0.8 + vec2(u_Time * 0.6, 0.0));
		float a = (band * t * (0.55 + n * 0.45) + core * t * 1.3) * fade;
		outc = emit(mix(u_Color2.rgb, u_Color.rgb, core * t), a * u_Color.a);
	}
	else if (u_Type == 3) // telegraph circle
	{
		float fill = u_Params.x;
		float rim = 1.0 - smoothstep(0.0, 0.08, abs(r - 0.94));
		float disc = (1.0 - smoothstep(0.92, 0.98, r)) * 0.22;
		float grow = (1.0 - smoothstep(fill - 0.04, fill, r)) * (1.0 - smoothstep(0.92, 0.98, r)) * 0.35;
		float pulse = 0.75 + 0.25 * sin(u_Time * 18.0);
		outc = emit(u_Color.rgb, (rim * pulse + disc + grow) * u_Color.a);
	}
	else if (u_Type == 4) // telegraph charge lane
	{
		float ang = u_Params.x;
		vec2 q = vec2(cos(-ang) * p.x - sin(-ang) * p.y, sin(-ang) * p.x + cos(-ang) * p.y);
		float halfW = u_Params.y;
		float fill = u_Params.z;
		float inside = step(0.0, q.x) * (1.0 - smoothstep(0.94, 1.0, q.x)) * (1.0 - smoothstep(halfW * 0.85, halfW, abs(q.y)));
		float edge = (1.0 - smoothstep(0.0, halfW * 0.18, abs(abs(q.y) - halfW * 0.9))) * inside;
		float chevron = fract((q.x - abs(q.y) * 0.8) * 6.0 - u_Time * 3.0);
		chevron = smoothstep(0.0, 0.2, chevron) * (1.0 - smoothstep(0.35, 0.55, chevron));
		float grow = step(q.x, fill);
		float a = inside * (0.16 + chevron * 0.3 * grow + grow * 0.14) + edge * 0.7;
		outc = emit(u_Color.rgb, a * u_Color.a);
	}
	else if (u_Type == 5) // flame
	{
		vec2 q = vec2(p.x, -p.y);                   // y up, -1 at the base
		float h = (q.y + 1.0) * 0.5;                // 0 base .. 1 tip
		float n1 = fxNoise(vec2(q.x * 0.35, h * 0.5 - u_Time * 0.9));
		float n2 = fxNoise(vec2(q.x * 0.9 + 3.1, h * 1.1 - u_Time * 1.7));
		float width = mix(0.85, 0.05, pow(h, 0.8)) * (0.8 + n1 * 0.5);
		float x = abs(q.x + (n2 - 0.5) * 0.5 * h);
		float body = 1.0 - smoothstep(width * 0.55, width, x);
		body *= 1.0 - smoothstep(0.55 + n1 * 0.4, 1.0, h);
		float heat = body * (1.0 - h * 0.9);
		vec3 col = mix(vec3(0.95, 0.25, 0.08), vec3(1.0, 0.72, 0.22), smoothstep(0.1, 0.5, heat));
		col = mix(col, vec3(1.0, 0.97, 0.8), smoothstep(0.55, 0.9, heat));
		outc = emit(col, body * u_Color.a);
	}
	else if (u_Type == 6) // light pillar
	{
		float life = u_Params.x;
		float x = abs(p.x);
		float vertical = smoothstep(1.0, 0.2, p.y) * smoothstep(-1.0, -0.4, p.y) + smoothstep(0.7, 1.0, p.y) * 0.0;
		float beam = pow(max(0.0, 1.0 - x), 3.0) * (1.0 - smoothstep(-1.0, 1.0, -p.y) * 0.4);
		float sparks = step(0.93, fxNoise(vec2(p.x * 2.0, p.y * 0.6 + u_Time * 0.8))) * (1.0 - x);
		float a = (beam * smoothstep(-1.0, 0.6, p.y) + sparks) * (1.0 - life) * min(1.0, life * 8.0);
		outc = emit(mix(u_Color2.rgb, u_Color.rgb, beam), a * u_Color.a * (vertical * 0.3 + 0.7));
	}
	else if (u_Type == 7) // sparkle
	{
		float rot = u_Params.x;
		vec2 q = vec2(cos(rot) * p.x - sin(rot) * p.y, sin(rot) * p.x + cos(rot) * p.y);
		float star = max(0.0, 1.0 - abs(q.x) * 8.0 - abs(q.y) * 1.1) + max(0.0, 1.0 - abs(q.y) * 8.0 - abs(q.x) * 1.1);
		float core = pow(max(0.0, 1.0 - r * 2.2), 2.0);
		outc = emit(u_Color.rgb, (star * 0.9 + core) * u_Color.a);
	}

	FragColor = outc;
}
