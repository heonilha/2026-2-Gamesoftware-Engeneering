#version 330

// Continuous terrain: every pixel is un-projected back to world space and shaded by
// splat-mapping tileable textures with a low-res terrain mask (R dirt, G stone, B soil layer,
// A water). Noise breaks up the mask edges so there are no visible tile boundaries.
// Wind waves, water ripples, glints, foam and cloud shadows are all animated here.

in vec2 v_Pos;

uniform vec2 u_Screen;
uniform vec2 u_Cam;
uniform float u_WorldSize;
uniform float u_Time;
uniform float u_LayerBScale;
uniform float u_Wind;

uniform sampler2D u_Mask;
uniform sampler2D u_Grass;
uniform sampler2D u_Dirt;
uniform sampler2D u_Stone;
uniform sampler2D u_LayerB;
uniform sampler2D u_Sand;
uniform sampler2D u_Noise;

layout(location = 0) out vec4 FragColor;

void main()
{
	vec2 iso = v_Pos - u_Screen * 0.5 + u_Cam;
	vec2 world = vec2(iso.x / 32.0 + iso.y / 16.0, iso.y / 16.0 - iso.x / 32.0) * 0.5;

	vec4 m = texture(u_Mask, world / u_WorldSize);
	float n = texture(u_Noise, world * 0.093).r;
	float nf = texture(u_Noise, world * 0.41).g;
	float nl = texture(u_Noise, world * 0.021).b;
	float jitter = (n - 0.5) * 0.36 + (nf - 0.5) * 0.14;

	float wDirt = smoothstep(0.44, 0.56, m.r + jitter);
	float wStone = smoothstep(0.46, 0.54, m.g + jitter * 0.5);
	float wLayerB = smoothstep(0.42, 0.58, m.b + jitter * 0.5);
	float water = m.a + jitter * 0.45;
	float wWater = smoothstep(0.52, 0.57, water);
	float wSand = smoothstep(0.24, 0.40, water) * (1.0 - wWater);

	vec3 grass = texture(u_Grass, world * 0.25).rgb;
	grass *= mix(vec3(0.90, 0.97, 0.88), vec3(1.10, 1.06, 0.90), nl);
	// wind rolling over the meadow: slow bright bands drifting diagonally
	float gust = sin(dot(world, vec2(0.33, 0.21)) * 1.4 - u_Time * 1.3 + (nl - 0.5) * 4.0);
	grass *= 1.0 + smoothstep(0.55, 1.0, gust) * 0.07 * u_Wind;
	vec3 dirt = texture(u_Dirt, world * 0.3).rgb;
	vec3 stone = texture(u_Stone, world * 0.4).rgb;
	vec3 layerB = texture(u_LayerB, world * u_LayerBScale).rgb;
	vec3 sand = texture(u_Sand, world * 0.3).rgb;

	vec3 col = grass;
	// darker grass "lip" where it meets paths, soil and paving -- reads as depth
	col *= 1.0 - smoothstep(0.20, 0.46, m.r + jitter) * (1.0 - wDirt) * 0.22;
	col = mix(col, layerB, wLayerB);
	col *= 1.0 - smoothstep(0.25, 0.47, m.b + jitter * 0.25) * (1.0 - wLayerB) * 0.12;
	col = mix(col, dirt, wDirt);
	col *= 1.0 - smoothstep(0.30, 0.46, m.g + jitter * 0.5) * (1.0 - wStone) * 0.20;
	col = mix(col, stone, wStone);
	col = mix(col, sand, wSand);
	// wet sand darkens right at the waterline
	col *= 1.0 - smoothstep(0.40, 0.52, water) * (1.0 - wWater) * 0.25;

	if (wWater > 0.0)
	{
		float depth = smoothstep(0.57, 0.95, water);
		vec3 wc = mix(vec3(0.33, 0.66, 0.70), vec3(0.13, 0.36, 0.52), depth);
		vec2 flow = vec2(u_Time * 0.035, u_Time * 0.021);
		float r1 = texture(u_Noise, world * 0.21 + flow).r;
		float r2 = texture(u_Noise, world * 0.27 - vec2(u_Time * 0.028, -u_Time * 0.017)).g;
		float ripple = r1 + r2;
		wc += vec3(0.07, 0.09, 0.09) * smoothstep(1.0, 1.2, ripple);
		wc += vec3(0.55, 0.55, 0.50) * smoothstep(1.30, 1.36, ripple) * (1.0 - depth * 0.5);
		// caustic light net in the shallows
		float c1 = texture(u_Noise, world * 0.55 + flow * 3.0).b;
		float c2 = texture(u_Noise, world * 0.61 - flow * 2.4).r;
		float caustic = 1.0 - abs(c1 - c2) * 6.0;
		wc += vec3(0.10, 0.14, 0.12) * clamp(caustic, 0.0, 1.0) * (1.0 - depth);
		// sun glints twinkling on the surface
		float g1 = texture(u_Noise, world * 1.7 + vec2(u_Time * 0.09, 0.0)).g;
		float g2 = texture(u_Noise, world * 1.9 - vec2(0.0, u_Time * 0.07)).r;
		wc += vec3(1.0, 0.98, 0.9) * smoothstep(0.86, 0.9, g1 * g2 * 1.55) * 0.8;
		// sky reflection gradient
		wc = mix(wc, vec3(0.62, 0.78, 0.86), smoothstep(0.3, 0.9, nl) * 0.12);
		float foam = smoothstep(0.52, 0.56, water) - smoothstep(0.58, 0.66, water);
		foam *= 0.55 + 0.45 * sin(u_Time * 1.7 + world.x * 2.3 + world.y * 1.7);
		wc = mix(wc, vec3(0.92, 0.97, 0.95), clamp(foam, 0.0, 1.0) * 0.7);
		col = mix(col, wc, wWater);
	}

	// slow drifting cloud shadows
	float cloud = texture(u_Noise, world * 0.011 + vec2(u_Time * 0.0045, u_Time * 0.0025)).b;
	col *= 1.0 - smoothstep(0.52, 0.72, cloud) * 0.16;

	// the forest floor darkens toward the map border
	float edgeDist = min(min(world.x, world.y), min(u_WorldSize - world.x, u_WorldSize - world.y));
	col *= mix(0.62, 1.0, smoothstep(-4.0, 10.0, edgeDist));

	// warm late-afternoon grade
	col *= vec3(1.05, 1.0, 0.9);
	FragColor = vec4(col, 1.0);
}
