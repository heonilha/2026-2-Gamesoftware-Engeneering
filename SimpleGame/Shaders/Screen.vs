#version 330

layout(location = 0) in vec2 a_Pos;

uniform vec2 u_Screen;

out vec2 v_Pos;

void main()
{
	v_Pos = a_Pos;
	gl_Position = vec4(a_Pos.x / u_Screen.x * 2.0 - 1.0, 1.0 - a_Pos.y / u_Screen.y * 2.0, 0.0, 1.0);
}
