#version 330

layout(location = 0) in vec2 a_Pos;
layout(location = 1) in vec2 a_UV;
layout(location = 2) in vec4 a_Color;

uniform vec2 u_Screen;

out vec2 v_UV;
out vec4 v_Color;

void main()
{
	v_UV = a_UV;
	v_Color = a_Color;
	gl_Position = vec4(a_Pos.x / u_Screen.x * 2.0 - 1.0, 1.0 - a_Pos.y / u_Screen.y * 2.0, 0.0, 1.0);
}
