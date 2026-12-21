#version 450 core

#include "../common/colour.glsl"

in vec2 v_uv;
out vec4 frag_colour;

layout(binding = 0) uniform sampler2D u_nutrient_tex;
layout(binding = 1) uniform sampler2D u_toxicity_tex;
layout(binding = 2) uniform sampler2D u_pheromone_tex;
layout(binding = 3) uniform sampler2D u_temperature_tex;

uniform float u_nutrient_weight;
uniform float u_toxicity_weight;
uniform float u_pheromone_weight;
uniform float u_temperature_weight;

void main() {
    float n = texture(u_nutrient_tex, v_uv).r;
    float tx = texture(u_toxicity_tex, v_uv).r;
    float ph = texture(u_pheromone_tex, v_uv).r;
    float tp = texture(u_temperature_tex, v_uv).r;

    vec3 col = vec3(0.032, 0.038, 0.048);
    col = mix(col, eid_nutrient_heatmap(n), clamp(u_nutrient_weight, 0.0, 1.0));
    col += eid_toxicity_heatmap(tx) * clamp(u_toxicity_weight, 0.0, 1.0) * 0.70;
    col += vec3(0.32, 0.64, 0.96) * clamp(ph * u_pheromone_weight, 0.0, 1.0) * 0.55;
    col += vec3(0.85, 0.42, 0.22) * clamp((tp - 0.5) * u_temperature_weight, 0.0, 1.0) * 0.25;

    // Subtle scientific grid overlay.
    vec2 grid = abs(fract(v_uv * 16.0 - 0.5) - 0.5) / max(fwidth(v_uv * 16.0), 1e-4);
    float line = 1.0 - min(min(grid.x, grid.y), 1.0);
    col += vec3(0.10, 0.14, 0.18) * line * 0.28;

    frag_colour = vec4(col, 1.0);
}
