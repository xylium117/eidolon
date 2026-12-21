#version 450 core

// Per-vertex quad corner in [-1, 1]
layout(location = 0) in vec2 a_quad_pos;

// Per-instance organism attributes (packed from eid_organism_instance_t)
layout(location = 1) in vec2  i_world_pos;
layout(location = 2) in vec2  i_vel;
layout(location = 3) in float i_radius;
layout(location = 4) in float i_energy_norm;
layout(location = 5) in float i_health;
layout(location = 6) in float i_species_hue;
layout(location = 7) in float i_food_pref;     // 0 = herbivore, 1 = carnivore
layout(location = 8) in float i_behaviour;

layout(std140, binding = 0) uniform CameraBlock {
    mat4 u_view_proj;
    vec2 u_viewport;
    float u_time;
    int u_vis_mode;
};

out vec2 v_local_uv;
out float v_energy;
out float v_health;
out float v_species_hue;
out float v_food_pref;
out float v_behaviour;
out float v_speed_norm;

void main() {
    float speed = length(i_vel);
    vec2 fwd = (speed > 1e-4) ? (i_vel / speed) : vec2(1.0, 0.0);
    vec2 right = vec2(-fwd.y, fwd.x);

    // Orient local quad along heading so organisms render as elongated cells/swimmers.
    float stretch = 1.0 + clamp(speed * 0.012, 0.0, 0.45);
    vec2 local = vec2(a_quad_pos.x * stretch, a_quad_pos.y) * i_radius * 1.45;
    vec2 world = i_world_pos + fwd * local.x + right * local.y;

    v_local_uv = a_quad_pos;
    v_energy = i_energy_norm;
    v_health = i_health;
    v_species_hue = i_species_hue;
    v_food_pref = i_food_pref;
    v_behaviour = i_behaviour;
    v_speed_norm = clamp(speed / 80.0, 0.0, 1.0);

    gl_Position = u_view_proj * vec4(world, 0.0, 1.0);
}
