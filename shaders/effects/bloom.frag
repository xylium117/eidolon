#version 450 core

in vec2 v_uv;
out vec4 frag_colour;

layout(binding = 0) uniform sampler2D u_scene_tex;
uniform float u_threshold;
uniform float u_intensity;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(u_scene_tex, 0));
    vec3 base = texture(u_scene_tex, v_uv).rgb;
    vec3 bloom = vec3(0.0);

    // Compact 5-tap glow kernel.
    const vec2 offsets[5] = vec2[](
        vec2(0.0, 0.0),
        vec2(1.5, 0.0),
        vec2(-1.5, 0.0),
        vec2(0.0, 1.5),
        vec2(0.0, -1.5)
    );
    for (int i = 0; i < 5; ++i) {
        vec3 s = texture(u_scene_tex, v_uv + offsets[i] * texel).rgb;
        float lum = dot(s, vec3(0.2126, 0.7152, 0.0722));
        bloom += max(s * (lum - u_threshold), vec3(0.0));
    }
    bloom *= 0.2;

    frag_colour = vec4(base + bloom * u_intensity, 1.0);
}
