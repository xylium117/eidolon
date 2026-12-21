#version 450 core

#include "../common/sdf.glsl"
#include "../common/noise.glsl"
#include "../common/colour.glsl"

in vec2 v_local_uv;
in float v_energy;
in float v_health;
in float v_species_hue;
in float v_food_pref;
in float v_behaviour;
in float v_speed_norm;

layout(std140, binding = 0) uniform CameraBlock {
    mat4 u_view_proj;
    vec2 u_viewport;
    float u_time;
    int u_vis_mode;
};

out vec4 frag_colour;

void main() {
    vec2 p = v_local_uv;
    float wobble = 0.04 * sin(u_time * 3.5 + p.x * 6.0 + v_species_hue * 25.0);
    // Two smoothly blended circles yield an organic cellular silhouette.
    float head = eid_sd_circle(p - vec2(0.18, 0.0), 0.46 + wobble);
    float tail = eid_sd_circle(p + vec2(0.24, wobble * 0.6), 0.30);
    float body = eid_smin(head, tail, 0.24);

    if (body > 0.20) {
        discard;
    }

    float membrane = smoothstep(0.03, -0.05, body);
    float glow = exp(-max(body, 0.0) * 14.0) * (0.28 + 0.55 * v_energy);
    float nucleus = smoothstep(0.18, 0.05, eid_sd_circle(p - vec2(0.14, 0.0), 0.14));
    float texture = eid_value_noise(p * 7.0 + vec2(v_species_hue * 19.0, u_time * 0.25));

    // Base tint reflects species or trophic level depending on visualization mode.
    vec3 base = eid_species_colour(v_species_hue);
    if (u_vis_mode == 3) {
        base = mix(vec3(0.18, 0.22, 0.32), vec3(0.20, 0.96, 0.84), v_energy);
    } else if (u_vis_mode == 11) {
        base = mix(vec3(0.16, 0.82, 0.68), vec3(0.95, 0.32, 0.46), v_food_pref);
    }

    // Highlight carnivores with subtle violet/coral rim.
    vec3 trophic_rim = mix(vec3(0.20, 0.88, 0.78), vec3(0.92, 0.30, 0.48), v_food_pref);
    vec3 core = base * (0.55 + 0.45 * v_energy) * (0.85 + 0.25 * texture);
    core = mix(core, vec3(0.92, 0.98, 1.0), nucleus * 0.45 * v_energy);

    // Health-modulated outer membrane ring.
    float rim = smoothstep(0.03, -0.02, body) - smoothstep(-0.08, -0.14, body);
    vec3 col = core * membrane + trophic_rim * rim * (0.5 + 0.5 * v_health) + base * glow * 0.45;
    float alpha = clamp(membrane * 0.92 + glow * 0.55, 0.0, 1.0);
    frag_colour = vec4(col, alpha);
}
