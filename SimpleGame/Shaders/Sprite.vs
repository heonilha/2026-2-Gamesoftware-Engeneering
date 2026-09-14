#version 330

layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;
layout(location = 3) in vec4 a_Fx;      // flash, dissolve, outline, flashRed
layout(location = 4) in vec2 a_Sway;    // amplitude at this vertex (px), phase

uniform vec2 u_Screen;
uniform float u_Time;

out vec2 v_UV;
out vec4 v_Color;
out vec4 v_Fx;

void main()
{
	v_UV = a_UV;
	v_Color = a_Color;
	v_Fx = a_Fx;
	vec2 pos = a_Pos;
	// wind: two out-of-phase sines so neighbouring plants never move in lockstep
	pos.x += a_Sway.x * (sin(u_Time * 1.7 + a_Sway.y) * 0.75 + sin(u_Time * 3.1 + a_Sway.y * 1.9) * 0.3);
	gl_Position = vec4(pos.x / u_Screen.x * 2.0 - 1.0, 1.0 - pos.y / u_Screen.y * 2.0, 0.0, 1.0);
}
