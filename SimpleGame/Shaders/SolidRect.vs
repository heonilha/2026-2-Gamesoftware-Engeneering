#version 330

in vec3 a_Position;
uniform vec4 u_Trans; // xy = screen position, zw = scale (sizeX, sizeY)

void main()
{
	vec4 newPosition;
	newPosition.x = a_Position.x * u_Trans.z + u_Trans.x;
	newPosition.y = a_Position.y * u_Trans.w + u_Trans.y;
	newPosition.z = 0;
	newPosition.w= 1;
	gl_Position = newPosition;
}
