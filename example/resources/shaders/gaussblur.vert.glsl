#version 450

layout (location = 0) out vec2 v_uv;

const vec2 screen[4] = vec2[](
	vec2(-1.0f, -1.0f),
	vec2(-1.0f, 1.0f),
	vec2(1.0f, 1.0f),
	vec2(1.0f, -1.0f)
);

void main() {
	vec2 v = screen[gl_VertexIndex];
	gl_Position = vec4(v, 0.0, 1.0);
	v_uv = (v + 1.0) * 0.5;
}