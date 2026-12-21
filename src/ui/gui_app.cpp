#include "eidolon/ui/gui_app.h"

#ifdef EIDOLON_HAS_GUI

#include <glad/glad.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "eidolon/analytics/lineage.h"
#include "eidolon/behaviour/utility_ai.h"
#include "eidolon/core/thread_pool.h"
#include "eidolon/ecology/disturbances.h"
#include "eidolon/persistence/checkpoint.h"
#include "eidolon/persistence/sqlite_store.h"
#include "eidolon/rendering/gpu_compute.h"
#include "eidolon/rendering/render_state.h"
#include "eidolon/ui/app_icon_data.h"

#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

namespace {

const char* kFieldVertSrc = R"GLSL(
#version 450 core
layout(location = 0) in vec2 a_pos;
uniform vec4 u_world_rect;
uniform vec4 u_cam;
uniform vec2 u_viewport;
out vec2 v_uv;
void main() {
    v_uv = a_pos * 0.5 + 0.5;
    vec2 world = mix(u_world_rect.xy, u_world_rect.zw, v_uv);
    vec2 ndc = (world - u_cam.xy) * u_cam.z / (u_viewport * 0.5);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)GLSL";

const char* kFieldFragSrc = R"GLSL(
#version 450 core
in vec2 v_uv;
out vec4 frag_colour;

layout(binding = 0) uniform sampler2D u_nutrient_tex;
layout(binding = 1) uniform sampler2D u_toxicity_tex;
layout(binding = 2) uniform sampler2D u_pheromone_tex;
layout(binding = 3) uniform sampler2D u_temperature_tex;
layout(binding = 4) uniform sampler2D u_carrion_tex;
layout(binding = 5) uniform sampler2D u_elevation_tex;
layout(binding = 6) uniform sampler2D u_plankton_tex;
layout(binding = 7) uniform sampler2D u_microbes_tex;
layout(binding = 8) uniform sampler2D u_fruits_tex;
layout(binding = 9) uniform sampler2D u_density_tex;

uniform vec4 u_world_rect;
uniform vec4 u_storm;
uniform float u_nutrient_scale;
uniform float u_nutrient_w;
uniform float u_toxicity_w;
uniform float u_pheromone_w;
uniform float u_temperature_w;
uniform float u_carrion_w;
uniform float u_density_w;
uniform float u_light;
uniform float u_time;
uniform float u_sea_level;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i), hash21(i + vec2(1.0, 0.0)), u.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), u.x),
        u.y
    );
}

vec3 nutrient_palette(float v) {
    v = clamp(v, 0.0, 1.0);
    vec3 c0 = vec3(0.032, 0.044, 0.060);
    vec3 c1 = vec3(0.045, 0.195, 0.205);
    vec3 c2 = vec3(0.110, 0.510, 0.430);
    vec3 c3 = vec3(0.450, 0.900, 0.710);
    if (v < 0.33) return mix(c0, c1, v / 0.33);
    if (v < 0.66) return mix(c1, c2, (v - 0.33) / 0.33);
    return mix(c2, c3, (v - 0.66) / 0.34);
}

void main() {
    float n  = clamp(texture(u_nutrient_tex, v_uv).r / max(u_nutrient_scale, 1e-4), 0.0, 1.0);
    float tx = clamp(texture(u_toxicity_tex, v_uv).r, 0.0, 1.0);
    float ph = clamp(texture(u_pheromone_tex, v_uv).r, 0.0, 1.0);
    float tp = clamp((texture(u_temperature_tex, v_uv).r - 4.0) / 32.0, 0.0, 1.0);
    float cr = clamp(texture(u_carrion_tex, v_uv).r / max(u_nutrient_scale * 0.45, 1e-4), 0.0, 1.0);
    float el = clamp(texture(u_elevation_tex, v_uv).r, 0.0, 1.0);
    float pl = clamp(texture(u_plankton_tex, v_uv).r / max(u_nutrient_scale, 1e-4), 0.0, 1.0);
    float mic = clamp(texture(u_microbes_tex, v_uv).r, 0.0, 1.0);
    float fr = clamp(texture(u_fruits_tex, v_uv).r / max(u_nutrient_scale * 0.4, 1e-4), 0.0, 1.0);

    // Procedural biome base: water basins (caustics) -> fertile plains -> alpine ridges
    float water_mask = 1.0 - smoothstep(u_sea_level - 0.10, u_sea_level + 0.02, el);
    float ridge_mask = smoothstep(0.68, 0.88, el);
    float caustic = vnoise(v_uv * 28.0 + vec2(u_time * 0.25, -u_time * 0.18));
    float flora_tex = vnoise(v_uv * 42.0);

    vec3 water_col = vec3(0.020, 0.052, 0.088) + vec3(0.025, 0.060, 0.080) * caustic;
    vec3 plain_col = vec3(0.045, 0.056, 0.064) + vec3(0.020, 0.042, 0.030) * flora_tex;
    vec3 ridge_col = vec3(0.075, 0.080, 0.092);

    vec3 terrain = mix(plain_col, water_col, water_mask);
    terrain = mix(terrain, ridge_col, ridge_mask);

    float contour = abs(fract(el * 12.0) - 0.5);
    terrain += vec3(0.045, 0.062, 0.074) * smoothstep(0.04, 0.0, contour);

    vec3 flora = nutrient_palette(n) * (0.85 + 0.30 * flora_tex);
    vec3 col = mix(terrain, flora, clamp(u_nutrient_w, 0.0, 1.0) * (0.45 + 0.50 * n) * (1.0 - water_mask * 0.7));
    col += vec3(0.14, 0.30, 0.10) * mic * (1.0 - water_mask) * 0.20;
    if (fr > 0.002 && u_nutrient_w > 0.01) {
        float fruit_speck = smoothstep(0.45, 0.90, vnoise(v_uv * 58.0));
        col += vec3(0.95, 0.58, 0.22) * fr * (0.40 + 0.60 * fruit_speck) * (1.0 - water_mask) * clamp(u_nutrient_w, 0.0, 1.0) * 0.55;
    }
    col += vec3(0.08, 0.62, 0.56) * pl * water_mask * clamp(u_nutrient_w, 0.0, 1.0) * 0.85;

    // Decaying carrion amber clusters
    if (cr > 0.002 && u_carrion_w > 0.01) {
        float cr_speck = smoothstep(0.35, 0.85, vnoise(v_uv * 64.0 + vec2(u_time * 0.08)));
        col += vec3(0.90, 0.54, 0.14) * cr * (0.65 + 0.45 * cr_speck) * clamp(u_carrion_w, 0.0, 1.0);
    }

    // Swirling toxic miasma
    if (tx > 0.002 && u_toxicity_w > 0.01) {
        float tox_swirl = vnoise(v_uv * 22.0 + vec2(-u_time * 0.3, u_time * 0.2));
        col += vec3(0.82, 0.18, 0.54) * tx * (0.70 + 0.50 * tox_swirl) * clamp(u_toxicity_w, 0.0, 1.0);
    }

    // Bioluminescent chemical pheromone filaments
    if (ph > 0.002 && u_pheromone_w > 0.01) {
        float ph_wisp = vnoise(v_uv * 36.0 + vec2(u_time * 0.35, u_time * 0.15));
        col += vec3(0.28, 0.72, 1.00) * ph * (0.60 + 0.60 * ph_wisp) * clamp(u_pheromone_w, 0.0, 1.0);
    }

    // Optional thermal tint
    col += vec3(0.88, 0.38, 0.16) * max(tp - 0.45, 0.0) * clamp(u_temperature_w, 0.0, 1.0) * 0.48;

    // Optional 500k+ GPU compute atomic population density heatmap
    if (u_density_w > 0.01) {
        float dn = clamp(texture(u_density_tex, v_uv).r, 0.0, 1.0);
        vec3 dcol = mix(vec3(0.10, 0.68, 0.92), vec3(0.98, 0.34, 0.72), dn);
        col = mix(col, col + dcol * (0.25 + 0.95 * dn), clamp(u_density_w, 0.0, 1.0) * smoothstep(0.01, 0.25, dn));
    }

    // Day/Night & Seasonal atmosphere (night shifts toward cool moonlight indigo)
    float day_t = clamp(u_light, 0.15, 1.0);
    vec3 night_tint = vec3(0.45, 0.55, 0.85);
    col *= mix(night_tint * 0.62, vec3(1.04, 1.02, 0.98), day_t);

    // Moving weather front / rainstorm shadow + shimmering rain bands
    if (u_storm.z > 1.0) {
        vec2 wpos = v_uv * max(u_world_rect.zw, vec2(1.0));
        vec2 d_st = abs(wpos - u_storm.xy);
        d_st = min(d_st, max(u_world_rect.zw, vec2(1.0)) - d_st);
        float storm_d = length(d_st);
        float storm_mask = 1.0 - smoothstep(u_storm.z * 0.55, u_storm.z, storm_d);
        float rain_streak = smoothstep(0.60, 0.95, vnoise(v_uv * 95.0 + vec2(u_time * 1.4, -u_time * 2.2)));
        col = mix(col, col * vec3(0.72, 0.80, 0.95) + vec3(0.06, 0.12, 0.22) * rain_streak, storm_mask * 0.65);
    }

    // Subtle scientific grid
    vec2 g = abs(fract(v_uv * 16.0 - 0.5) - 0.5) / max(fwidth(v_uv * 16.0), 1e-4);
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    col += vec3(0.10, 0.16, 0.22) * line * 0.20;

    frag_colour = vec4(col, 1.0);
}
)GLSL";

const char* kOrgVertSrc = R"GLSL(
#version 450 core
layout(location = 0) in vec2 a_quad_pos;

layout(location = 1)  in vec2  i_world_pos;
layout(location = 2)  in vec2  i_vel;
layout(location = 3)  in float i_radius;
layout(location = 4)  in float i_energy_norm;
layout(location = 5)  in float i_health;
layout(location = 6)  in float i_species_hue;
layout(location = 7)  in float i_food_pref;
layout(location = 8)  in float i_behaviour;
layout(location = 9)  in float i_armor;
layout(location = 10) in float i_infected;
layout(location = 11) in float i_detritivory;
layout(location = 12) in float i_camouflage;
layout(location = 13) in float i_gut_norm;
layout(location = 14) in float i_growth_stage;
layout(location = 15) in float i_segments;
layout(location = 16) in float i_fin_size;
layout(location = 17) in float i_sleep_state;

uniform vec4 u_cam;
uniform vec2 u_viewport;

out vec2  v_uv;
out float v_energy;
out float v_health;
out float v_hue;
out float v_pref;
out float v_behav;
out float v_armor;
out float v_infected;
out float v_detrit;
out float v_camo;
out float v_gut;
out float v_growth;
out float v_segments;
out float v_fin_size;
out float v_sleep;
out float v_speed_norm;

void main() {
    float speed = length(i_vel);
    vec2 fwd = (speed > 1e-4) ? (i_vel / speed) : vec2(1.0, 0.0);
    vec2 right = vec2(-fwd.y, fwd.x);
    float stretch = 1.0 + clamp(speed * 0.012, 0.0, 0.48);
    vec2 local = vec2(a_quad_pos.x * stretch, a_quad_pos.y) * max(i_radius, 1.5) * 1.65;
    vec2 world = i_world_pos + fwd * local.x + right * local.y;
    vec2 ndc = (world - u_cam.xy) * u_cam.z / (u_viewport * 0.5);

    v_uv = a_quad_pos;
    v_energy = i_energy_norm;
    v_health = i_health;
    v_hue = i_species_hue;
    v_pref = i_food_pref;
    v_behav = i_behaviour;
    v_armor = i_armor;
    v_infected = i_infected;
    v_detrit = i_detritivory;
    v_camo = i_camouflage;
    v_gut = i_gut_norm;
    v_growth = i_growth_stage;
    v_segments = i_segments;
    v_fin_size = i_fin_size;
    v_sleep = i_sleep_state;
    v_speed_norm = clamp(speed / 65.0, 0.0, 1.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)GLSL";

const char* kOrgFragSrc = R"GLSL(
#version 450 core
in vec2  v_uv;
in float v_energy;
in float v_health;
in float v_hue;
in float v_pref;
in float v_behav;
in float v_armor;
in float v_infected;
in float v_detrit;
in float v_camo;
in float v_gut;
in float v_growth;
in float v_segments;
in float v_fin_size;
in float v_sleep;
in float v_speed_norm;

uniform float u_time;
uniform int u_vis_mode;
uniform int u_has_highlight;
uniform float u_highlight_hue;

out vec4 frag_colour;

float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1e-5), 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

float sd_capsule(vec2 p, vec2 a, vec2 b, float r) {
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

vec3 species_colour(float h) {
    vec3 a = vec3(0.46, 0.54, 0.60);
    vec3 b = vec3(0.42, 0.42, 0.36);
    vec3 d = vec3(0.48, 0.22, 0.05);
    return a + b * cos(6.2831853 * (h + d));
}

void main() {
    vec2 p = v_uv;
    if (dot(p, p) > 1.05) discard;
    float is_asleep = step(0.5, v_sleep);
    float beat = 3.5 + 7.5 * v_speed_norm;
    float wag = (1.0 - is_asleep) * 0.065 * sin(u_time * beat - p.x * 5.5 + v_hue * 25.0);

    // Guild-specific & evolved multi-segment anatomical silhouette
    float is_pred = smoothstep(0.45, 0.65, v_pref);
    float is_scav = smoothstep(0.45, 0.65, v_detrit) * (1.0 - is_pred);

    float head_r = mix(0.36, 0.31, is_pred) + 0.04 * is_scav;
    float body = length(p - vec2(0.22, 0.0)) - head_r;
    int n_seg = clamp(int(v_segments + 0.5), 1, 5);
    for (int s = 1; s < 5; ++s) {
        if (s < n_seg) {
            float t = float(s) / float(max(n_seg - 1, 1));
            float sx = mix(0.16, -0.46, t);
            float sy = wag * t * 1.15;
            float sr = head_r * mix(0.86, 0.46, t);
            body = smin(body, length(p - vec2(sx, sy)) - sr, 0.14);
        }
    }
    float tail = sd_capsule(p, vec2(-0.14, 0.0), vec2(-0.64, wag * 1.45), mix(0.15, 0.09, is_pred));
    body = smin(body, tail, 0.16);

    // Lateral swimming / steering fins (evolved EID_GENE_FIN_SIZE)
    if (v_fin_size > 0.05) {
        float fin_len = 0.18 + 0.28 * v_fin_size;
        float fin_flap = wag * 0.65;
        float f1 = sd_capsule(p, vec2(0.05, 0.16), vec2(-0.12 - fin_len * 0.35, 0.18 + fin_len + fin_flap), 0.038);
        float f2 = sd_capsule(p, vec2(0.05, -0.16), vec2(-0.12 - fin_len * 0.35, -0.18 - fin_len - fin_flap), 0.038);
        body = smin(body, min(f1, f2), 0.05);
    }

    // Predator snapping mandibles
    float mandibles = 1.0;
    if (is_pred > 0.1) {
        float snap = (int(v_behav + 0.5) == 5) ? 0.08 * abs(sin(u_time * 12.0)) : 0.02;
        float m1 = sd_capsule(p, vec2(0.44, 0.14 - snap), vec2(0.68, 0.05 - snap), 0.045);
        float m2 = sd_capsule(p, vec2(0.44, -0.14 + snap), vec2(0.68, -0.05 + snap), 0.045);
        mandibles = min(m1, m2);
        body = smin(body, mandibles, 0.04 * is_pred);
    }

    // Scavenger sweeping sensory barbels
    if (is_scav > 0.1) {
        float b1 = sd_capsule(p, vec2(0.42, 0.16), vec2(0.64, 0.32 + wag * 0.5), 0.032);
        float b2 = sd_capsule(p, vec2(0.42, -0.16), vec2(0.64, -0.32 - wag * 0.5), 0.032);
        body = smin(body, min(b1, b2), 0.04 * is_scav);
    }

    if (body > 0.25) discard;

    float membrane = smoothstep(0.03, -0.04, body);
    float glow = exp(-max(body, 0.0) * 11.5) * (0.30 + 0.55 * v_energy) * mix(1.0, 0.35, is_asleep);

    // Internal anatomy: nucleus + gut vacuole (glows warm amber when full)
    float nucleus = smoothstep(0.14, 0.03, length(p - vec2(0.18, 0.0)) - 0.11);
    float gut = smoothstep(0.16, 0.04, length(p - vec2(-0.04, 0.0)) - (0.08 + 0.10 * v_gut));

    // Dorsal segmented armor plates
    float plate_band = smoothstep(0.04, 0.0, abs(fract(p.x * 6.0) - 0.5) - 0.12) *
                       smoothstep(0.24, 0.08, abs(p.y)) * step(-0.20, p.x) * step(p.x, 0.34);

    vec3 base = species_colour(v_hue);
    if (u_vis_mode == 3) {
        base = mix(vec3(0.20, 0.24, 0.36), vec3(0.22, 0.96, 0.84), v_energy);
    } else if (u_vis_mode == 9) {
        int bi = int(v_behav + 0.5);
        if (bi == 4) base = vec3(0.98, 0.82, 0.24);
        else if (bi == 5) base = vec3(0.96, 0.26, 0.38);
        else if (bi == 1) base = vec3(0.22, 0.88, 0.72);
        else if (bi == 6) base = vec3(0.42, 0.66, 0.98);
        else if (bi == 3) base = vec3(0.82, 0.44, 0.96);
        else base = vec3(0.55, 0.62, 0.70);
    } else if (u_vis_mode == 11) {
        base = mix(vec3(0.18, 0.86, 0.72), vec3(0.96, 0.26, 0.42), clamp(v_pref * 1.4, 0.0, 1.0));
        if (is_scav > 0.3) base = vec3(0.92, 0.66, 0.24);
    }

    // Camouflage softens contrast toward dark ecosystem background
    base = mix(base, vec3(0.14, 0.24, 0.22), v_camo * 0.55);

    vec3 core = base * (0.52 + 0.48 * v_energy);
    core = mix(core, vec3(0.98, 0.68, 0.22), gut * v_gut * 0.75);
    core = mix(core, vec3(0.92, 0.98, 1.0), nucleus * (0.42 * v_energy + 0.15));
    core = mix(core, vec3(0.76, 0.82, 0.90), plate_band * v_armor * 0.55);

    // Health warning fractures when injured
    if (v_health < 0.45) {
        float dmg = (0.45 - v_health) / 0.45;
        core = mix(core, vec3(0.98, 0.18, 0.22), dmg * 0.45);
    }

    vec3 trophic_rim = mix(vec3(0.22, 0.92, 0.80), vec3(0.98, 0.26, 0.42), clamp(v_pref * 1.5, 0.0, 1.0));
    vec3 armor_col = mix(trophic_rim, vec3(0.90, 0.94, 1.0), clamp(v_armor, 0.0, 1.0));
    float rim_thick = -0.06 - 0.07 * v_armor;
    float rim = smoothstep(0.03, -0.02, body) - smoothstep(rim_thick, rim_thick - 0.05, body);

    // Red Queen pulsing pathogen spores
    float pulse = 0.65 + 0.35 * sin(u_time * 9.0);
    vec3 infect_glow = vec3(0.74, 0.98, 0.22) * v_infected * pulse * glow * 1.05;

    vec3 col = core * membrane + armor_col * rim * (0.55 + 0.45 * v_health) + base * glow * 0.42 + infect_glow;

    // Juveniles are slightly more translucent than adults
    float maturity_alpha = 0.72 + 0.26 * clamp(v_growth, 0.35, 1.0);
    float alpha = clamp((membrane * maturity_alpha + glow * 0.55 + v_infected * glow * 0.40), 0.0, 1.0);

    // Species filter highlight from interactive Mutation Tree
    if (u_has_highlight == 1) {
        float diff = abs(v_hue - u_highlight_hue);
        if (diff > 0.002) {
            alpha *= 0.20;
            col *= 0.45;
        }
    }

    frag_colour = vec4(col, alpha);
}
)GLSL";

const char* kBloomVertSrc = R"GLSL(
#version 450 core
layout(location = 0) in vec2 a_pos;
out vec2 v_uv;
void main() {
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
)GLSL";

const char* kBloomFragSrc = R"GLSL(
#version 450 core
in vec2 v_uv;
out vec4 frag_colour;

layout(binding = 0) uniform sampler2D u_scene_tex;
uniform float u_bloom_intensity;

void main() {
    vec3 base = texture(u_scene_tex, v_uv).rgb;
    if (u_bloom_intensity < 0.01) {
        frag_colour = vec4(base, 1.0);
        return;
    }
    vec2 texel = 1.0 / vec2(textureSize(u_scene_tex, 0));
    vec3 bloom = vec3(0.0);

    const vec2 offsets[9] = vec2[](
        vec2( 0.0,  0.0),
        vec2( 1.5,  0.0), vec2(-1.5,  0.0),
        vec2( 0.0,  1.5), vec2( 0.0, -1.5),
        vec2( 2.8,  2.8), vec2(-2.8,  2.8),
        vec2( 2.8, -2.8), vec2(-2.8, -2.8)
    );
    for (int i = 0; i < 9; ++i) {
        vec3 s = texture(u_scene_tex, v_uv + offsets[i] * texel).rgb;
        float lum = dot(s, vec3(0.2126, 0.7152, 0.0722));
        bloom += max(s * (lum - 0.38), vec3(0.0));
    }
    bloom *= (1.0 / 9.0);
    frag_colour = vec4(base + bloom * u_bloom_intensity, 1.0);
}
)GLSL";

GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader compile error: %s\n", log);
    }
    return s;
}

GLuint link_program(const char* vs_src, const char* fs_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

GLuint create_field_texture(uint32_t w, uint32_t h) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, (GLsizei)w, (GLsizei)h, 0, GL_RED, GL_FLOAT, nullptr);
    return tex;
}

float species_hue_f(uint32_t species_id) {
    float x = (float)(species_id * 2654435761U) * (1.0f / 4294967296.0f);
    return x - std::floor(x);
}

ImU32 species_imgui_col(uint32_t species_id, float alpha = 1.0f) {
    float h = species_hue_f(species_id);
    float r = 0.46f + 0.42f * std::cos(6.2831853f * (h + 0.48f));
    float g = 0.54f + 0.42f * std::cos(6.2831853f * (h + 0.22f));
    float b = 0.60f + 0.36f * std::cos(6.2831853f * (h + 0.05f));
    return IM_COL32(
        (int)std::clamp(r * 255.0f, 0.0f, 255.0f), (int)std::clamp(g * 255.0f, 0.0f, 255.0f),
        (int)std::clamp(b * 255.0f, 0.0f, 255.0f), (int)std::clamp(alpha * 255.0f, 0.0f, 255.0f));
}

const char* behaviour_name(uint8_t b) {
    switch (b) {
    case EID_EXT_WANDER:
        return "Wander";
    case EID_EXT_FORAGE:
        return "Forage";
    case EID_EXT_REST:
        return "Rest";
    case EID_EXT_REPRODUCE:
        return "Reproduce";
    case EID_EXT_FLEE:
        return "Flee";
    case EID_EXT_HUNT:
        return "Hunt";
    case EID_EXT_FOLLOW_SIGNAL:
        return "Follow Signal";
    default:
        return "Unknown";
    }
}

struct TreeCanvasView {
    float pan_x = 0.0f;
    float pan_y = 0.0f;
    float zoom = 1.0f;
    bool panning = false;
    ImVec2 last_mouse{0.0f, 0.0f};

    void handle_pan_zoom(bool hovered) {
        ImGuiIO& io = ImGui::GetIO();
        if (hovered && io.MouseWheel != 0.0f) {
            float factor = (io.MouseWheel > 0.0f) ? 1.12f : (1.0f / 1.12f);
            zoom = std::clamp(zoom * factor, 0.35f, 3.5f);
        }
        if (hovered && ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            if (panning) {
                pan_x += io.MousePos.x - last_mouse.x;
                pan_y += io.MousePos.y - last_mouse.y;
            }
            panning = true;
            last_mouse = io.MousePos;
        } else {
            panning = false;
        }
    }
};

void collect_dfs_clades(const eid_species_registry_t* reg, uint32_t parent_id,
                        std::vector<uint32_t>& out_indices, std::vector<uint8_t>& visited,
                        int depth) {
    if (depth > 32 || out_indices.size() >= 256U)
        return;
    for (uint32_t i = 0; i < reg->count && out_indices.size() < 256U; ++i) {
        if (visited[i])
            continue;
        if (reg->records[i].parent_species_id == parent_id) {
            visited[i] = 1;
            out_indices.push_back(i);
            collect_dfs_clades(reg, reg->records[i].species_id, out_indices, visited, depth + 1);
        }
    }
}

void draw_mutation_tree_window(const eid_species_registry_t* reg, uint64_t current_tick,
                               uint32_t& highlight_species_id, bool* p_open) {
    if (!*p_open)
        return;
    ImGui::SetNextWindowPos(ImVec2(348, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(780, 340), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Phylogenetic & Mutation Graph", p_open)) {
        ImGui::End();
        return;
    }

    static TreeCanvasView clad_view;
    static int trait_x_gene = (int)EID_GENE_FOOD_PREFERENCE;
    static int trait_y_gene = (int)EID_GENE_AQUATIC;

    ImGui::Text("Clades: %u total | %u active | RMB: Pan | Wheel: Zoom", reg->count,
                reg->active_count);
    if (highlight_species_id != 0U) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Clear Filter"))
            highlight_species_id = 0U;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset View")) {
        clad_view.pan_x = 0.0f;
        clad_view.pan_y = 0.0f;
        clad_view.zoom = 1.0f;
    }

    if (ImGui::BeginTabBar("MutationGraphTabs")) {
        if (ImGui::BeginTabItem("Recursive Cladogram")) {
            ImVec2 avail = ImGui::GetContentRegionAvail();
            if (avail.x < 100.0f)
                avail.x = 100.0f;
            if (avail.y < 100.0f)
                avail.y = 100.0f;

            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), IM_COL32(10, 13, 20, 235),
                              4.0f);
            dl->PushClipRect(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), true);
            ImGui::InvisibleButton("clad_canvas", avail);
            bool hovered_canvas = ImGui::IsItemHovered();
            bool clicked = hovered_canvas && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            clad_view.handle_pan_zoom(hovered_canvas);

            /* Build DFS clade ordering so child branches sit directly beneath their parent */
            std::vector<uint32_t> order;
            order.reserve(256);
            if (reg->count > 0U) {
                std::vector<uint8_t> visited(reg->count, 0);
                collect_dfs_clades(reg, 0U, order, visited, 0);
                for (uint32_t i = 0; i < reg->count && order.size() < 256U; ++i) {
                    if (!visited[i]) {
                        visited[i] = 1;
                        order.push_back(i);
                        collect_dfs_clades(reg, reg->records[i].species_id, order, visited, 0);
                    }
                }
            }

            if (!order.empty()) {
                std::vector<int> lane_of_species(reg->count + 2U, -1);
                for (size_t l = 0; l < order.size(); ++l) {
                    uint32_t sid = reg->records[order[l]].species_id;
                    if (sid < lane_of_species.size())
                        lane_of_species[sid] = (int)l;
                }

                float max_t = (float)std::max<uint64_t>(current_tick, 10ULL);
                float pad_l = 28.0f, pad_r = 36.0f, pad_t = 18.0f, pad_b = 22.0f;
                float plot_w = std::max(avail.x - pad_l - pad_r, 40.0f) * clad_view.zoom;
                float lane_h = std::max(14.0f, (avail.y - pad_t - pad_b) /
                                                   (float)std::max<size_t>(order.size(), 1U)) *
                               clad_view.zoom;
                float ox = p0.x + pad_l + clad_view.pan_x;
                float oy = p0.y + pad_t + clad_view.pan_y;

                for (int g = 0; g <= 4; ++g) {
                    float gx = ox + plot_w * ((float)g / 4.0f);
                    dl->AddLine(ImVec2(gx, p0.y + 4.0f), ImVec2(gx, p0.y + avail.y - 16.0f),
                                IM_COL32(28, 40, 52, 140));
                    char tbuf[32];
                    std::snprintf(tbuf, sizeof(tbuf), "t=%llu",
                                  (unsigned long long)(max_t * g / 4.0f));
                    dl->AddText(ImVec2(gx - 12.0f, p0.y + avail.y - 15.0f),
                                IM_COL32(130, 150, 168, 200), tbuf);
                }

                ImVec2 mouse = ImGui::GetMousePos();
                for (size_t l = 0; l < order.size(); ++l) {
                    const eid_species_record_t& r = reg->records[order[l]];
                    float x0 = ox + ((float)r.origin_tick / max_t) * plot_w;
                    uint64_t end_t = r.extinct ? r.extinct_tick : current_tick;
                    float x1 = ox + ((float)end_t / max_t) * plot_w;
                    if (x1 < x0 + 6.0f)
                        x1 = x0 + 6.0f;
                    float y = oy + ((float)l + 0.5f) * lane_h;
                    ImU32 col = species_imgui_col(r.species_id, r.extinct ? 0.35f : 0.95f);

                    if (r.parent_species_id > 0U && r.parent_species_id < lane_of_species.size()) {
                        int pl = lane_of_species[r.parent_species_id];
                        if (pl >= 0) {
                            float py = oy + ((float)pl + 0.5f) * lane_h;
                            dl->AddBezierCubic(ImVec2(x0 - 10.0f, py), ImVec2(x0 - 2.0f, py),
                                               ImVec2(x0 - 8.0f, y), ImVec2(x0, y),
                                               IM_COL32(140, 175, 205, 160), 1.4f);
                        }
                    }

                    float thick = r.extinct
                                      ? 1.5f
                                      : std::clamp(2.0f + std::sqrt((float)r.member_count) * 0.45f,
                                                   2.0f, 8.0f);
                    dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), col, thick);
                    dl->AddCircleFilled(ImVec2(x0, y),
                                        (r.species_id == highlight_species_id) ? 6.5f : 4.2f, col);

                    if (r.extinct) {
                        dl->AddLine(ImVec2(x1 - 3, y - 3), ImVec2(x1 + 3, y + 3),
                                    IM_COL32(220, 80, 95, 180), 1.2f);
                        dl->AddLine(ImVec2(x1 - 3, y + 3), ImVec2(x1 + 3, y - 3),
                                    IM_COL32(220, 80, 95, 180), 1.2f);
                    }
                    if (r.parent_species_id > 0U && lane_h >= 13.0f) {
                        const eid_gene_spec_t* gs =
                            eid_gene_spec_get((eid_gene_id_t)r.dominant_gene);
                        if (gs) {
                            char mbuf[40];
                            std::snprintf(mbuf, sizeof(mbuf), "%c%.6s",
                                          (r.dominant_delta >= 0.0f ? '+' : '-'), gs->name);
                            dl->AddText(ImVec2(x0 + 6.0f, y - 7.0f), IM_COL32(195, 215, 230, 190),
                                        mbuf);
                        }
                    }
                    if (r.species_id == highlight_species_id) {
                        dl->AddCircle(ImVec2(x0, y), 9.0f, IM_COL32(255, 255, 255, 230), 16, 1.8f);
                    }

                    if (hovered_canvas) {
                        float dx = mouse.x - x0, dy = mouse.y - y;
                        bool near_node =
                            (dx * dx + dy * dy <= 100.0f) ||
                            (mouse.x >= x0 && mouse.x <= x1 && std::fabs(mouse.y - y) <= 6.0f);
                        if (near_node) {
                            const eid_gene_spec_t* gs =
                                eid_gene_spec_get((eid_gene_id_t)r.dominant_gene);
                            ImGui::BeginTooltip();
                            ImGui::Text("Species #%u %s", r.species_id,
                                        r.extinct ? "[EXTINCT]" : "[ACTIVE]");
                            ImGui::Text("Parent: #%u | Origin: t=%llu | Live: %u | Peak: %u",
                                        r.parent_species_id, (unsigned long long)r.origin_tick,
                                        r.member_count, r.peak_count);
                            if (r.parent_species_id > 0U && gs) {
                                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.82f, 1.0f),
                                                   "Key Mutation: %s (%+.3f) | Dist=%.3f", gs->name,
                                                   r.dominant_delta, r.divergence_dist);
                            }
                            ImGui::EndTooltip();
                            if (clicked) {
                                highlight_species_id =
                                    (highlight_species_id == r.species_id) ? 0U : r.species_id;
                            }
                        }
                    }
                }
            }
            dl->PopClipRect();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("2D Adaptive Radiation (Trait Space)")) {
            const char* gene_names[EID_GENE_COUNT];
            for (int g = 0; g < EID_GENE_COUNT; ++g) {
                gene_names[g] = eid_gene_spec_get((eid_gene_id_t)g)->name;
            }
            ImGui::SetNextItemWidth(160.0f);
            ImGui::Combo("X Gene", &trait_x_gene, gene_names, EID_GENE_COUNT);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160.0f);
            ImGui::Combo("Y Gene", &trait_y_gene, gene_names, EID_GENE_COUNT);

            ImVec2 avail = ImGui::GetContentRegionAvail();
            if (avail.x < 100.0f)
                avail.x = 100.0f;
            if (avail.y < 100.0f)
                avail.y = 100.0f;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), IM_COL32(10, 13, 20, 235),
                              4.0f);
            ImGui::InvisibleButton("trait_space_canvas", avail);
            bool hovered = ImGui::IsItemHovered();
            bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            ImVec2 mouse = ImGui::GetMousePos();

            float pad = 22.0f;
            float pw = std::max(avail.x - pad * 2.0f, 30.0f);
            float ph = std::max(avail.y - pad * 2.0f, 30.0f);
            auto to_pt = [&](const eid_genome_t& g) -> ImVec2 {
                float nx =
                    eid_genome_normalize_gene((eid_gene_id_t)trait_x_gene, g.genes[trait_x_gene]);
                float ny =
                    eid_genome_normalize_gene((eid_gene_id_t)trait_y_gene, g.genes[trait_y_gene]);
                return ImVec2(p0.x + pad + nx * pw, p0.y + avail.y - pad - ny * ph);
            };

            for (uint32_t i = 0; i < reg->count; ++i) {
                const eid_species_record_t& r = reg->records[i];
                ImVec2 pos = to_pt(r.representative);
                if (r.parent_species_id > 0U && r.parent_species_id <= reg->count) {
                    ImVec2 ppos = to_pt(reg->records[r.parent_species_id - 1U].representative);
                    dl->AddLine(ppos, pos, IM_COL32(130, 175, 205, 135), 1.4f);
                }
            }
            for (uint32_t i = 0; i < reg->count; ++i) {
                const eid_species_record_t& r = reg->records[i];
                ImVec2 pos = to_pt(r.representative);
                float rad = r.extinct ? 3.5f
                                      : std::clamp(4.5f + std::sqrt((float)r.member_count) * 0.45f,
                                                   4.5f, 12.0f);
                dl->AddCircleFilled(pos, rad,
                                    species_imgui_col(r.species_id, r.extinct ? 0.35f : 0.95f));
                if (r.species_id == highlight_species_id) {
                    dl->AddCircle(pos, rad + 3.0f, IM_COL32(255, 255, 255, 230), 16, 1.6f);
                }
                if (hovered) {
                    float dx = mouse.x - pos.x, dy = mouse.y - pos.y;
                    if (dx * dx + dy * dy <= (rad + 5.0f) * (rad + 5.0f)) {
                        ImGui::BeginTooltip();
                        ImGui::Text("Species #%u (n=%u, peak=%u)", r.species_id, r.member_count,
                                    r.peak_count);
                        ImGui::Text("%s=%.3f | %s=%.3f", gene_names[trait_x_gene],
                                    r.representative.genes[trait_x_gene], gene_names[trait_y_gene],
                                    r.representative.genes[trait_y_gene]);
                        ImGui::EndTooltip();
                        if (clicked) {
                            highlight_species_id =
                                (highlight_species_id == r.species_id) ? 0U : r.species_id;
                        }
                    }
                }
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

int measure_descendant_leaves(const eid_lineage_log_t* log, uint64_t id, int depth, int max_depth) {
    if (depth >= max_depth)
        return 1;
    const eid_lineage_entry_t* kids[8];
    uint32_t nk = eid_lineage_find_children(log, id, kids, 8U);
    if (nk == 0U)
        return 1;
    int sum = 0;
    for (uint32_t i = 0; i < nk; ++i) {
        sum += measure_descendant_leaves(log, kids[i]->id, depth + 1, max_depth);
    }
    return std::max(sum, 1);
}

void draw_pedigree_node(ImDrawList* dl, eid_simulation_t* sim, const eid_lineage_entry_t* e,
                        ImVec2 pos, bool is_center, bool hovered_canvas, bool clicked_canvas,
                        eid_handle_t& selected, uint64_t& selected_org_id) {
    if (!e)
        return;
    bool alive = (e->death_cause == EID_DEATH_ALIVE);
    ImU32 sp_col = species_imgui_col(e->species_id, alive ? 0.95f : 0.45f);
    float rad = is_center ? 11.0f : 7.5f;
    dl->AddCircleFilled(pos, rad, sp_col);
    dl->AddCircle(pos, rad + 2.0f,
                  alive ? IM_COL32(70, 240, 215, 220) : IM_COL32(120, 125, 135, 160), 16,
                  is_center ? 2.0f : 1.2f);
    char lbl[24];
    std::snprintf(lbl, sizeof(lbl), "#%llu", (unsigned long long)e->id);
    dl->AddText(ImVec2(pos.x - 16.0f, pos.y + rad + 2.0f), IM_COL32(195, 215, 230, 220), lbl);

    if (hovered_canvas) {
        ImVec2 m = ImGui::GetMousePos();
        float dx = m.x - pos.x, dy = m.y - pos.y;
        if (dx * dx + dy * dy <= (rad + 5.0f) * (rad + 5.0f)) {
            ImGui::BeginTooltip();
            ImGui::Text("Org #%llu | Species #%u | Gen %u", (unsigned long long)e->id,
                        e->species_id, e->generation);
            ImGui::Text("Born: t=%llu | Status: %s", (unsigned long long)e->birth_tick,
                        eid_death_cause_str(e->death_cause));
            if (e->death_cause != EID_DEATH_ALIVE) {
                ImGui::Text("Died: t=%llu", (unsigned long long)e->death_tick);
            }
            if (e->parent_a_id != 0ULL) {
                const eid_gene_spec_t* gs = eid_gene_spec_get((eid_gene_id_t)e->mutated_gene);
                if (gs) {
                    ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.82f, 1.0f),
                                       "Top Shift: %s (%+.3f) | %s", gs->name, e->mutated_delta,
                                       e->parent_b_id != 0ULL ? "Sexual" : "Asexual");
                }
            }
            ImGui::EndTooltip();

            if (clicked_canvas && e->id != selected_org_id) {
                selected_org_id = e->id;
                selected = eid_handle_invalid();
                if (alive) {
                    for (uint32_t k = 0; k < sim->organisms.high_water; ++k) {
                        if (sim->organisms.pool.alive[k] && sim->organisms.id[k] == e->id) {
                            selected.index = k;
                            selected.generation = sim->organisms.pool.generations[k];
                            break;
                        }
                    }
                }
            }
        }
    }
}

void draw_ancestors_recursive(ImDrawList* dl, eid_simulation_t* sim, uint64_t id, ImVec2 pos,
                              float span_x, float step_y, int depth, int max_depth,
                              bool hovered_canvas, bool clicked_canvas, eid_handle_t& selected,
                              uint64_t& selected_org_id) {
    if (depth >= max_depth || id == 0ULL)
        return;
    const eid_lineage_entry_t* e = eid_lineage_find(&sim->lineage, id);
    if (!e)
        return;

    const eid_lineage_entry_t* pa = eid_lineage_find(&sim->lineage, e->parent_a_id);
    const eid_lineage_entry_t* pb = eid_lineage_find(&sim->lineage, e->parent_b_id);
    if (pa && pb) {
        ImVec2 pos_a(pos.x - span_x * 0.5f, pos.y - step_y);
        ImVec2 pos_b(pos.x + span_x * 0.5f, pos.y - step_y);
        dl->AddLine(pos_a, pos, IM_COL32(105, 165, 200, 170), 1.4f);
        dl->AddLine(pos_b, pos, IM_COL32(175, 120, 215, 170), 1.4f);
        draw_ancestors_recursive(dl, sim, pa->id, pos_a, span_x * 0.5f, step_y, depth + 1,
                                 max_depth, hovered_canvas, clicked_canvas, selected,
                                 selected_org_id);
        draw_ancestors_recursive(dl, sim, pb->id, pos_b, span_x * 0.5f, step_y, depth + 1,
                                 max_depth, hovered_canvas, clicked_canvas, selected,
                                 selected_org_id);
        draw_pedigree_node(dl, sim, pa, pos_a, false, hovered_canvas, clicked_canvas, selected,
                           selected_org_id);
        draw_pedigree_node(dl, sim, pb, pos_b, false, hovered_canvas, clicked_canvas, selected,
                           selected_org_id);
    } else if (pa) {
        ImVec2 pos_a(pos.x, pos.y - step_y);
        dl->AddLine(pos_a, pos, IM_COL32(105, 165, 200, 170), 1.4f);
        draw_ancestors_recursive(dl, sim, pa->id, pos_a, span_x * 0.5f, step_y, depth + 1,
                                 max_depth, hovered_canvas, clicked_canvas, selected,
                                 selected_org_id);
        draw_pedigree_node(dl, sim, pa, pos_a, false, hovered_canvas, clicked_canvas, selected,
                           selected_org_id);
    }
}

void draw_descendants_recursive(ImDrawList* dl, eid_simulation_t* sim, uint64_t id, ImVec2 pos,
                                float left_x, float right_x, float step_y, int depth, int max_depth,
                                bool hovered_canvas, bool clicked_canvas, eid_handle_t& selected,
                                uint64_t& selected_org_id) {
    if (depth >= max_depth || id == 0ULL)
        return;
    const eid_lineage_entry_t* kids[8];
    uint32_t nk = eid_lineage_find_children(&sim->lineage, id, kids, 8U);
    if (nk == 0U)
        return;

    int total_leaves = 0;
    int leaf_counts[8] = {0};
    for (uint32_t i = 0; i < nk; ++i) {
        leaf_counts[i] =
            measure_descendant_leaves(&sim->lineage, kids[i]->id, depth + 1, max_depth);
        total_leaves += leaf_counts[i];
    }

    float cur_x = left_x;
    float width = right_x - left_x;
    for (uint32_t i = 0; i < nk; ++i) {
        float slice_w = width * ((float)leaf_counts[i] / (float)std::max(total_leaves, 1));
        ImVec2 cpos(cur_x + slice_w * 0.5f, pos.y + step_y);
        dl->AddBezierCubic(pos, ImVec2(pos.x, pos.y + step_y * 0.45f),
                           ImVec2(cpos.x, cpos.y - step_y * 0.45f), cpos,
                           IM_COL32(85, 195, 170, 175), 1.4f);
        draw_descendants_recursive(dl, sim, kids[i]->id, cpos, cur_x, cur_x + slice_w, step_y,
                                   depth + 1, max_depth, hovered_canvas, clicked_canvas, selected,
                                   selected_org_id);
        draw_pedigree_node(dl, sim, kids[i], cpos, false, hovered_canvas, clicked_canvas, selected,
                           selected_org_id);
        cur_x += slice_w;
    }
}

void draw_deep_family_tree_window(eid_simulation_t* sim, eid_handle_t& selected,
                                  uint64_t& selected_org_id, bool* p_open) {
    if (!*p_open)
        return;
    ImGui::SetNextWindowPos(ImVec2(348, 360), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(780, 310), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Deep Family Tree (Pedigree)", p_open)) {
        ImGui::End();
        return;
    }

    static TreeCanvasView fam_view;
    static int depth_up = 3;
    static int depth_down = 3;

    ImGui::SetNextItemWidth(90.0f);
    ImGui::SliderInt("Up", &depth_up, 1, 5);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::SliderInt("Down", &depth_down, 1, 4);
    ImGui::SameLine();
    if (ImGui::SmallButton("Center")) {
        fam_view.pan_x = 0.0f;
        fam_view.pan_y = 0.0f;
        fam_view.zoom = 1.0f;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("RMB: Pan | Wheel: Zoom | Click node to switch focus");

    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x < 100.0f)
        avail.x = 100.0f;
    if (avail.y < 100.0f)
        avail.y = 100.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), IM_COL32(10, 14, 22, 235), 4.0f);
    dl->PushClipRect(p0, ImVec2(p0.x + avail.x, p0.y + avail.y), true);
    ImGui::InvisibleButton("deep_pedigree_canvas", avail);
    bool hovered = ImGui::IsItemHovered();
    bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    fam_view.handle_pan_zoom(hovered);

    const eid_lineage_entry_t* self_e =
        (selected_org_id != 0ULL) ? eid_lineage_find(&sim->lineage, selected_org_id) : nullptr;
    if (self_e) {
        ImVec2 center(p0.x + avail.x * 0.5f + fam_view.pan_x,
                      p0.y + avail.y * 0.5f + fam_view.pan_y);
        float step_y = 48.0f * fam_view.zoom;
        float anc_span = std::max(280.0f, avail.x * 0.55f) * fam_view.zoom;
        int total_desc = measure_descendant_leaves(&sim->lineage, self_e->id, 0, depth_down);
        float desc_span = std::max(avail.x * 0.85f, (float)total_desc * 58.0f) * fam_view.zoom;

        draw_ancestors_recursive(dl, sim, self_e->id, center, anc_span, step_y, 0, depth_up,
                                 hovered, clicked, selected, selected_org_id);
        draw_descendants_recursive(dl, sim, self_e->id, center, center.x - desc_span * 0.5f,
                                   center.x + desc_span * 0.5f, step_y, 0, depth_down, hovered,
                                   clicked, selected, selected_org_id);
        draw_pedigree_node(dl, sim, self_e, center, true, hovered, clicked, selected,
                           selected_org_id);
    } else {
        dl->AddText(
            ImVec2(p0.x + 16.0f, p0.y + 16.0f), IM_COL32(150, 165, 180, 200),
            "Select an organism (Inspect tool) to explore its multi-generation Family Tree.");
    }

    dl->PopClipRect();
    ImGui::End();
}

void draw_family_pedigree(eid_simulation_t* sim, eid_handle_t& selected,
                          uint64_t& selected_org_id) {
    if (selected_org_id == 0ULL) {
        ImGui::TextDisabled("Select an organism to view its diploid Family Tree.");
        return;
    }

    const eid_lineage_entry_t* self_e = eid_lineage_find(&sim->lineage, selected_org_id);
    if (!self_e) {
        ImGui::TextDisabled("Lineage record unavailable.");
        return;
    }

    const eid_lineage_entry_t* pa = eid_lineage_find(&sim->lineage, self_e->parent_a_id);
    const eid_lineage_entry_t* pb = eid_lineage_find(&sim->lineage, self_e->parent_b_id);
    const eid_lineage_entry_t* children[6] = {nullptr};
    uint32_t n_child = eid_lineage_find_children(&sim->lineage, selected_org_id, children, 6U);

    ImVec2 avail = ImGui::GetContentRegionAvail();
    float h = 155.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + avail.x, p0.y + h), IM_COL32(12, 16, 24, 220), 4.0f);
    ImGui::InvisibleButton("pedigree_canvas", ImVec2(avail.x, h));
    ImVec2 mouse = ImGui::GetMousePos();
    bool clicked = ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);

    auto draw_node = [&](const eid_lineage_entry_t* e, ImVec2 pos, const char* tag,
                         bool is_center) {
        bool alive = (e && e->death_cause == EID_DEATH_ALIVE);
        ImU32 fill = is_center ? IM_COL32(45, 220, 195, 255)
                               : (alive ? IM_COL32(40, 170, 210, 230) : IM_COL32(80, 86, 96, 180));
        dl->AddCircleFilled(pos, is_center ? 11.0f : 8.0f, fill);
        dl->AddCircle(pos, is_center ? 13.0f : 9.5f, IM_COL32(220, 240, 255, 160), 16, 1.2f);
        dl->AddText(ImVec2(pos.x - 18.0f, pos.y + 11.0f), IM_COL32(190, 210, 225, 220), tag);

        if (e && ImGui::IsItemHovered()) {
            float dx = mouse.x - pos.x, dy = mouse.y - pos.y;
            if (dx * dx + dy * dy <= 144.0f) {
                ImGui::BeginTooltip();
                ImGui::Text("Org #%llu | Species #%u | Gen %u", (unsigned long long)e->id,
                            e->species_id, e->generation);
                ImGui::Text("Status: %s", eid_death_cause_str(e->death_cause));
                ImGui::EndTooltip();

                if (clicked && e->id != selected_org_id) {
                    selected_org_id = e->id;
                    selected = eid_handle_invalid();
                    if (alive) {
                        for (uint32_t k = 0; k < sim->organisms.high_water; ++k) {
                            if (sim->organisms.pool.alive[k] && sim->organisms.id[k] == e->id) {
                                selected.index = k;
                                selected.generation = sim->organisms.pool.generations[k];
                                break;
                            }
                        }
                    }
                }
            }
        }
    };

    ImVec2 center(p0.x + avail.x * 0.5f, p0.y + 72.0f);
    ImVec2 pos_pa(p0.x + avail.x * 0.30f, p0.y + 22.0f);
    ImVec2 pos_pb(p0.x + avail.x * 0.70f, p0.y + 22.0f);

    if (pa) {
        dl->AddLine(pos_pa, center, IM_COL32(110, 150, 180, 180), 1.5f);
        char lbl[24];
        std::snprintf(lbl, sizeof(lbl), "#%llu", (unsigned long long)pa->id);
        draw_node(pa, pos_pa, lbl, false);
    }
    if (pb) {
        dl->AddLine(pos_pb, center, IM_COL32(165, 120, 210, 180), 1.5f);
        char lbl[24];
        std::snprintf(lbl, sizeof(lbl), "#%llu", (unsigned long long)pb->id);
        draw_node(pb, pos_pb, lbl, false);
    }

    for (uint32_t c = 0; c < n_child; ++c) {
        float cx = p0.x + avail.x * (((float)c + 1.0f) / (float)(n_child + 1U));
        ImVec2 pos_c(cx, p0.y + 124.0f);
        dl->AddLine(center, pos_c, IM_COL32(90, 180, 160, 180), 1.4f);
        char lbl[24];
        std::snprintf(lbl, sizeof(lbl), "#%llu", (unsigned long long)children[c]->id);
        draw_node(children[c], pos_c, lbl, false);
    }

    char slbl[24];
    std::snprintf(slbl, sizeof(slbl), "#%llu", (unsigned long long)selected_org_id);
    draw_node(self_e, center, slbl, true);
}

enum class WorldTool {
    Inspect = 0,
    PaintFood = 1,
    DropToxicity = 2,
    SpawnHerbivore = 3,
    SpawnPredator = 4,
    SpawnScavenger = 5,
    SpawnSymbiont = 6,
    SpawnParasite = 7,
    SpawnAquatic = 8
};

struct GuiInputState {
    eid_camera_t* cam = nullptr;
    bool panning = false;
    double last_x = 0.0;
    double last_y = 0.0;
};

void scroll_callback(GLFWwindow* win, double /*xoff*/, double yoff) {
    if (ImGui::GetIO().WantCaptureMouse)
        return;
    auto* st = static_cast<GuiInputState*>(glfwGetWindowUserPointer(win));
    if (!st || !st->cam)
        return;
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    float factor = (yoff > 0.0) ? 1.15f : (1.0f / 1.15f);
    eid_camera_zoom_at(st->cam, factor, (float)mx, (float)my);
}

void apply_scientific_dark_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 5.0f;
    s.FrameRounding = 3.0f;
    s.GrabRounding = 3.0f;
    s.Colors[ImGuiCol_WindowBg] = ImVec4(0.052f, 0.062f, 0.080f, 0.90f);
    s.Colors[ImGuiCol_TitleBg] = ImVec4(0.042f, 0.052f, 0.068f, 1.0f);
    s.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.075f, 0.145f, 0.180f, 1.0f);
    s.Colors[ImGuiCol_FrameBg] = ImVec4(0.095f, 0.115f, 0.145f, 1.0f);
    s.Colors[ImGuiCol_Button] = ImVec4(0.090f, 0.240f, 0.265f, 0.90f);
    s.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.130f, 0.380f, 0.400f, 1.0f);
    s.Colors[ImGuiCol_ButtonActive] = ImVec4(0.180f, 0.540f, 0.560f, 1.0f);
    s.Colors[ImGuiCol_SliderGrab] = ImVec4(0.24f, 0.84f, 0.76f, 1.0f);
    s.Colors[ImGuiCol_PlotLines] = ImVec4(0.24f, 0.88f, 0.78f, 1.0f);
}

} // namespace

extern "C" int eid_gui_run(const eid_sim_config_t* initial_config, const char* sqlite_path) {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW.\n");
        return 1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(
        1520, 900, "Eidolon — Evolutionary Biosphere Research Workstation", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create OpenGL 4.5 GLFW window.\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    GLFWimage app_icon;
    app_icon.width = EID_APP_ICON_WIDTH;
    app_icon.height = EID_APP_ICON_HEIGHT;
    app_icon.pixels = const_cast<unsigned char*>(EID_APP_ICON_RGBA);
    glfwSetWindowIcon(window, 1, &app_icon);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL functions via GLAD.\n");
        glfwDestroyWindow(window);
        glfwTerminate();
        return 1;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    apply_scientific_dark_theme();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 450");

    eid_sim_config_t cfg = initial_config ? *initial_config : eid_sim_config_default();
    uint32_t max_cores = eid_hardware_concurrency();
    if (cfg.worker_threads <= 1U) {
        cfg.worker_threads = max_cores;
    }
    cfg.fast_realtime_mode = true;
    eid_simulation_t sim;
    if (eid_simulation_init(&sim, &cfg) != EID_OK) {
        std::fprintf(stderr, "Failed to initialize simulation.\n");
        return 1;
    }

    eid_render_snapshot_t snap;
    eid_render_snapshot_init(&snap, cfg.max_population);

    eid_camera_t cam;
    eid_camera_init(&cam, sim.world.config.width, sim.world.config.height, 1520.0f, 900.0f);
    GuiInputState input_st;
    input_st.cam = &cam;
    glfwSetWindowUserPointer(window, &input_st);
    glfwSetScrollCallback(window, scroll_callback);

    GLuint field_prog = link_program(kFieldVertSrc, kFieldFragSrc);
    GLuint org_prog = link_program(kOrgVertSrc, kOrgFragSrc);
    GLuint bloom_prog = link_program(kBloomVertSrc, kBloomFragSrc);

    /* Cache uniform locations once at startup (zero driver lookups per frame) */
    const GLint uf_world_rect = glGetUniformLocation(field_prog, "u_world_rect");
    const GLint uf_cam = glGetUniformLocation(field_prog, "u_cam");
    const GLint uf_viewport = glGetUniformLocation(field_prog, "u_viewport");
    const GLint uf_nut_scale = glGetUniformLocation(field_prog, "u_nutrient_scale");
    const GLint uf_nut_w = glGetUniformLocation(field_prog, "u_nutrient_w");
    const GLint uf_tox_w = glGetUniformLocation(field_prog, "u_toxicity_w");
    const GLint uf_pher_w = glGetUniformLocation(field_prog, "u_pheromone_w");
    const GLint uf_temp_w = glGetUniformLocation(field_prog, "u_temperature_w");
    const GLint uf_carr_w = glGetUniformLocation(field_prog, "u_carrion_w");
    const GLint uf_dens_w = glGetUniformLocation(field_prog, "u_density_w");
    const GLint uf_light = glGetUniformLocation(field_prog, "u_light");
    const GLint uf_time = glGetUniformLocation(field_prog, "u_time");
    const GLint uf_sea_level = glGetUniformLocation(field_prog, "u_sea_level");
    const GLint uf_storm = glGetUniformLocation(field_prog, "u_storm");

    const GLint uo_cam = glGetUniformLocation(org_prog, "u_cam");
    const GLint uo_viewport = glGetUniformLocation(org_prog, "u_viewport");
    const GLint uo_time = glGetUniformLocation(org_prog, "u_time");
    const GLint uo_vis_mode = glGetUniformLocation(org_prog, "u_vis_mode");
    const GLint uo_has_highlight = glGetUniformLocation(org_prog, "u_has_highlight");
    const GLint uo_highlight_hue = glGetUniformLocation(org_prog, "u_highlight_hue");

    const GLint ub_bloom_int = glGetUniformLocation(bloom_prog, "u_bloom_intensity");

    const float quad_verts[12] = {-1.0f, -1.0f, 1.0f, -1.0f, 1.0f,  1.0f,
                                  -1.0f, -1.0f, 1.0f, 1.0f,  -1.0f, 1.0f};

    GLuint quad_vao = 0, quad_vbo = 0;
    glGenVertexArrays(1, &quad_vao);
    glGenBuffers(1, &quad_vbo);
    glBindVertexArray(quad_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

    GLuint org_vao = 0, inst_vbo = 0;
    glGenVertexArrays(1, &org_vao);
    glGenBuffers(1, &inst_vbo);
    glBindVertexArray(org_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

    glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
    const uint32_t kInstSlots = 3U;
    const size_t slot_bytes = (size_t)cfg.max_population * sizeof(eid_organism_instance_t);
    eid_organism_instance_t* mapped_inst = nullptr;
    bool persistent_vbo = false;
    GLsync slot_fences[3] = {nullptr, nullptr, nullptr};
    uint32_t cur_slot = 0U;

    if (glBufferStorage != nullptr && glDrawArraysInstancedBaseInstance != nullptr) {
        const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        glBufferStorage(GL_ARRAY_BUFFER, (GLsizeiptr)(slot_bytes * kInstSlots), nullptr, flags);
        mapped_inst = static_cast<eid_organism_instance_t*>(
            glMapBufferRange(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(slot_bytes * kInstSlots), flags));
        if (mapped_inst != nullptr) {
            persistent_vbo = true;
        }
    }
    if (!persistent_vbo) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)slot_bytes, nullptr, GL_STREAM_DRAW);
    }
    GLsizei stride = (GLsizei)sizeof(eid_organism_instance_t);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, pos_x));
    glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, vel_x));
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, radius));
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, energy_norm));
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, health));
    glVertexAttribDivisor(5, 1);
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, species_hue));
    glVertexAttribDivisor(6, 1);
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, food_pref));
    glVertexAttribDivisor(7, 1);
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, behaviour));
    glVertexAttribDivisor(8, 1);
    glEnableVertexAttribArray(9);
    glVertexAttribPointer(9, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, armor));
    glVertexAttribDivisor(9, 1);
    glEnableVertexAttribArray(10);
    glVertexAttribPointer(10, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, infected));
    glVertexAttribDivisor(10, 1);
    glEnableVertexAttribArray(11);
    glVertexAttribPointer(11, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, detritivory));
    glVertexAttribDivisor(11, 1);
    glEnableVertexAttribArray(12);
    glVertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, camouflage));
    glVertexAttribDivisor(12, 1);
    glEnableVertexAttribArray(13);
    glVertexAttribPointer(13, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, gut_norm));
    glVertexAttribDivisor(13, 1);
    glEnableVertexAttribArray(14);
    glVertexAttribPointer(14, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, growth_stage));
    glVertexAttribDivisor(14, 1);
    glEnableVertexAttribArray(15);
    glVertexAttribPointer(15, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, segments));
    glVertexAttribDivisor(15, 1);
    glEnableVertexAttribArray(16);
    glVertexAttribPointer(16, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, fin_size));
    glVertexAttribDivisor(16, 1);
    glEnableVertexAttribArray(17);
    glVertexAttribPointer(17, 1, GL_FLOAT, GL_FALSE, stride,
                          (void*)offsetof(eid_organism_instance_t, sleep_state));
    glVertexAttribDivisor(17, 1);

    /* Offscreen HDR Scene FBO for bioluminescent bloom */
    GLuint scene_fbo = 0, scene_tex = 0;
    int fbo_w = 0, fbo_h = 0;
    glGenFramebuffers(1, &scene_fbo);
    glGenTextures(1, &scene_tex);

    uint32_t gw = sim.world.config.grid_width;
    uint32_t gh = sim.world.config.grid_height;
    GLuint tex_nutr = create_field_texture(gw, gh);
    GLuint tex_tox = create_field_texture(gw, gh);
    GLuint tex_pher = create_field_texture(gw, gh);
    GLuint tex_temp = create_field_texture(gw, gh);
    GLuint tex_carr = create_field_texture(gw, gh);
    GLuint tex_elev = create_field_texture(gw, gh);
    GLuint tex_plank = create_field_texture(gw, gh);
    GLuint tex_microbes = create_field_texture(gw, gh);
    GLuint tex_fruits = create_field_texture(gw, gh);
    GLuint tex_density = create_field_texture(gw, gh);
    eid_gpu_compute_t* gpu_ctx =
        eid_gpu_compute_create(gw, gh, std::max(cfg.max_population, 524288U));
    eid_gpu_compute_bench_t gpu_bench = {};
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, tex_elev);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                    sim.world.elevation);
    bool elev_dirty = false;
    bool fields_dirty = true;

    eid_sqlite_store_t* db_store = nullptr;
    bool db_recording = false;
    char db_file_buf[128] = "eidolon_live.db";
    if (sqlite_path && sqlite_path[0] != '\0') {
        std::snprintf(db_file_buf, sizeof(db_file_buf), "%s", sqlite_path);
        if (eid_sqlite_store_open(&db_store, db_file_buf, "gui_live") == EID_OK) {
            db_recording = true;
        }
    }

    int ticks_per_frame = 1;
    int worker_threads = (int)(sim.config.worker_threads > 0U ? sim.config.worker_threads : 1U);
    bool frame_budget_60fps = true;
    double last_sim_ms = 0.0;
    int vis_mode = (int)EID_VIS_SPECIES;
    float w_nutrient = 0.85f, w_carrion = 0.90f, w_toxicity = 0.85f, w_pheromone = 0.70f,
          w_temperature = 0.0f;
    float bloom_intensity = 0.45f;
    WorldTool tool = WorldTool::Inspect;
    float brush_radius = 22.0f;
    eid_handle_t selected = eid_handle_invalid();
    uint64_t selected_org_id = 0ULL;
    bool follow_selected = false;
    bool show_phylo_tree = true;
    bool show_family_tree = true;
    bool show_rel_arcs = true;
    uint32_t highlight_species_id = 0U;
    char status_msg[128] = "Ready";

    constexpr size_t kHistMax = 240;
    constexpr size_t kPhaseMax = 1200;
    std::vector<float> hist_herb, hist_pred, hist_scav, hist_inf, hist_entropy;
    std::vector<float> hist_phase_h, hist_phase_p;
    std::vector<std::array<float, 8>> hist_muller;
    std::vector<uint32_t> muller_species(8, 0U);

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        int fb_w = 1520, fb_h = 900;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        if (fb_w < 1)
            fb_w = 1;
        if (fb_h < 1)
            fb_h = 1;
        cam.viewport_w = (float)fb_w;
        cam.viewport_h = (float)fb_h;

        if (fb_w != fbo_w || fb_h != fbo_h) {
            fbo_w = fb_w;
            fbo_h = fb_h;
            glBindTexture(GL_TEXTURE_2D, scene_tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, fbo_w, fbo_h, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_tex,
                                   0);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        }

        if (!ImGui::GetIO().WantCaptureMouse) {
            double mx = 0.0, my = 0.0;
            glfwGetCursorPos(window, &mx, &my);
            bool rmb = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
            bool lmb = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;

            if (rmb) {
                if (input_st.panning) {
                    float dx = (float)(mx - input_st.last_x) / cam.zoom;
                    float dy = (float)(my - input_st.last_y) / cam.zoom;
                    eid_camera_pan(&cam, -dx, dy);
                    follow_selected = false;
                }
                input_st.panning = true;
                input_st.last_x = mx;
                input_st.last_y = my;
            } else {
                input_st.panning = false;
            }

            if (lmb) {
                eid_vec2_t wp = eid_camera_screen_to_world(&cam, (float)mx, (float)my);
                if (tool == WorldTool::Inspect) {
                    eid_handle_t picked = eid_pick_organism(&sim.organisms, wp.x, wp.y,
                                                            12.0f / std::max(cam.zoom, 0.25f));
                    if (eid_entity_pool_is_valid(&sim.organisms.pool, picked)) {
                        selected = picked;
                        selected_org_id = sim.organisms.id[picked.index];
                    }
                } else if (tool == WorldTool::PaintFood) {
                    eid_world_paint_nutrient(&sim.world, wp.x, wp.y, brush_radius, 4.0f);
                    fields_dirty = true;
                } else if (tool == WorldTool::DropToxicity) {
                    eid_world_paint_toxicity(&sim.world, wp.x, wp.y, brush_radius, 0.25f);
                    fields_dirty = true;
                } else if (tool == WorldTool::SpawnHerbivore) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 0);
                } else if (tool == WorldTool::SpawnPredator) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 1);
                } else if (tool == WorldTool::SpawnScavenger) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 2);
                } else if (tool == WorldTool::SpawnSymbiont) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 4);
                } else if (tool == WorldTool::SpawnParasite) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 5);
                } else if (tool == WorldTool::SpawnAquatic) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 6);
                }
            }
        }

        if (!sim.paused) {
            auto t_sim0 = std::chrono::steady_clock::now();
            for (int s = 0; s < ticks_per_frame; ++s) {
                eid_simulation_step(&sim);
                if (sim.config.gpu_compute_fields && gpu_ctx != nullptr) {
                    (void)eid_gpu_compute_diffuse_field(
                        gpu_ctx, sim.world.nutrients, sim.world.config.diffusion_coeff, 0.0f,
                        sim.world.config.max_cell_nutrient, sim.world.cell_width,
                        sim.world.cell_height,
                        sim.world.config.boundary_mode == EID_BOUNDARY_TOROIDAL,
                        (float)sim.timestep.fixed_dt);
                }
                if (db_recording && db_store && (sim.stats.tick % 20ULL) == 0ULL) {
                    (void)eid_sqlite_store_record_snapshot(db_store, &sim);
                }
                if (frame_budget_60fps && s + 1 < ticks_per_frame) {
                    double elapsed_ms = std::chrono::duration<double, std::milli>(
                                            std::chrono::steady_clock::now() - t_sim0)
                                            .count();
                    if (elapsed_ms >= 10.5)
                        break;
                }
            }
            last_sim_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_sim0)
                    .count();
            fields_dirty = true;
            if (hist_herb.size() >= kHistMax) {
                hist_herb.erase(hist_herb.begin());
                hist_pred.erase(hist_pred.begin());
                hist_scav.erase(hist_scav.begin());
                hist_inf.erase(hist_inf.begin());
                hist_entropy.erase(hist_entropy.begin());
                hist_muller.erase(hist_muller.begin());
            }
            hist_herb.push_back((float)sim.stats.herbivore_count);
            hist_pred.push_back((float)sim.stats.predator_count);
            hist_scav.push_back((float)sim.stats.scavenger_count);
            hist_inf.push_back((float)sim.stats.infected_count);
            hist_entropy.push_back(sim.stats.species_entropy);

            if ((sim.stats.tick % 2ULL) == 0ULL) {
                if (hist_phase_h.size() >= kPhaseMax) {
                    hist_phase_h.erase(hist_phase_h.begin());
                    hist_phase_p.erase(hist_phase_p.begin());
                }
                hist_phase_h.push_back((float)sim.stats.herbivore_count);
                hist_phase_p.push_back((float)sim.stats.predator_count);
            }

            std::array<float, 8> mslice{};
            uint32_t m_n = std::min<uint32_t>(sim.species.count, 8U);
            for (uint32_t k = 0; k < m_n; ++k) {
                muller_species[k] = sim.species.records[k].species_id;
                mslice[k] = (float)sim.species.records[k].member_count;
            }
            hist_muller.push_back(mslice);
        }

        if (follow_selected && eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
            cam.center_x = sim.organisms.pos_x[selected.index];
            cam.center_y = sim.organisms.pos_y[selected.index];
        }

        if (elev_dirty) {
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, tex_elev);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.elevation);
            elev_dirty = false;
        }
        if (fields_dirty) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex_nutr);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.nutrients);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, tex_tox);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.toxicity);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, tex_pher);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.pheromone);
            glActiveTexture(GL_TEXTURE3);
            glBindTexture(GL_TEXTURE_2D, tex_temp);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.temperature);
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, tex_carr);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.carrion);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, tex_plank);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.plankton);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_2D, tex_microbes);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.microbes);
            glActiveTexture(GL_TEXTURE8);
            glBindTexture(GL_TEXTURE_2D, tex_fruits);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                            sim.world.fruits);
            fields_dirty = false;
        } else {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex_nutr);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, tex_tox);
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, tex_pher);
            glActiveTexture(GL_TEXTURE3);
            glBindTexture(GL_TEXTURE_2D, tex_temp);
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D, tex_carr);
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D, tex_elev);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, tex_plank);
            glActiveTexture(GL_TEXTURE7);
            glBindTexture(GL_TEXTURE_2D, tex_microbes);
            glActiveTexture(GL_TEXTURE8);
            glBindTexture(GL_TEXTURE_2D, tex_fruits);
        }

        uint32_t inst_count = 0U;
        uint32_t base_instance = 0U;
        if (persistent_vbo) {
            if (slot_fences[cur_slot] != nullptr) {
                glClientWaitSync(slot_fences[cur_slot], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ULL);
                glDeleteSync(slot_fences[cur_slot]);
                slot_fences[cur_slot] = nullptr;
            }
            eid_render_snapshot_t slot_snap = snap;
            base_instance = cur_slot * cfg.max_population;
            slot_snap.instances = mapped_inst + base_instance;
            inst_count = eid_render_snapshot_build(&slot_snap, &sim.organisms, sim.stats.tick,
                                                   (eid_vis_mode_t)vis_mode);
        } else {
            inst_count = eid_render_snapshot_build(&snap, &sim.organisms, sim.stats.tick,
                                                   (eid_vis_mode_t)vis_mode);
            glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
            if (inst_count > 0U) {
                glBufferSubData(GL_ARRAY_BUFFER, 0,
                                (GLsizeiptr)(inst_count * sizeof(eid_organism_instance_t)),
                                snap.instances);
            }
        }
        if (vis_mode == (int)EID_VIS_POPULATION_DENSITY && gpu_ctx != nullptr) {
            const eid_organism_instance_t* src_inst =
                persistent_vbo ? (mapped_inst + base_instance) : snap.instances;
            (void)eid_gpu_compute_splat_density(gpu_ctx, src_inst, inst_count,
                                                sim.world.config.width, sim.world.config.height,
                                                tex_density);
        }
        glActiveTexture(GL_TEXTURE9);
        glBindTexture(GL_TEXTURE_2D, tex_density);

        /* Pass 1: Render World + Organisms into Offscreen HDR FBO */
        glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.018f, 0.024f, 0.036f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        float t_sec = (float)glfwGetTime();
        glUseProgram(field_prog);
        glUniform4f(uf_world_rect, 0.0f, 0.0f, sim.world.config.width, sim.world.config.height);
        glUniform4f(uf_cam, cam.center_x, cam.center_y, cam.zoom, t_sec);
        glUniform2f(uf_viewport, cam.viewport_w, cam.viewport_h);
        glUniform1f(uf_nut_scale, sim.world.config.max_cell_nutrient);
        glUniform1f(uf_nut_w, w_nutrient);
        glUniform1f(uf_tox_w, w_toxicity);
        glUniform1f(uf_pher_w, w_pheromone);
        glUniform1f(uf_temp_w, w_temperature);
        glUniform1f(uf_carr_w, w_carrion);
        glUniform1f(uf_dens_w, (vis_mode == (int)EID_VIS_POPULATION_DENSITY) ? 1.0f : 0.0f);
        glUniform1f(uf_light, sim.world.current_light);
        glUniform1f(uf_time, t_sec);
        glUniform1f(uf_sea_level, sim.world.sea_level);
        glUniform4f(uf_storm, sim.world.storm_x, sim.world.storm_y, sim.world.storm_radius, 1.0f);
        glBindVertexArray(quad_vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        if (inst_count > 0U) {
            glUseProgram(org_prog);
            glUniform4f(uo_cam, cam.center_x, cam.center_y, cam.zoom, t_sec);
            glUniform2f(uo_viewport, cam.viewport_w, cam.viewport_h);
            glUniform1f(uo_time, t_sec);
            glUniform1i(uo_vis_mode, vis_mode);
            glUniform1i(uo_has_highlight, highlight_species_id != 0U ? 1 : 0);
            glUniform1f(uo_highlight_hue, species_hue_f(highlight_species_id));
            glBindVertexArray(org_vao);
            if (persistent_vbo) {
                glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, (GLsizei)inst_count,
                                                  (GLuint)base_instance);
                slot_fences[cur_slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
                cur_slot = (cur_slot + 1U) % kInstSlots;
            } else {
                glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)inst_count);
            }
        }

        /* Pass 2: Bioluminescent Bloom Composite to Screen */
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDisable(GL_BLEND);
        glUseProgram(bloom_prog);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, scene_tex);
        glUniform1f(ub_bloom_int, bloom_intensity);
        glBindVertexArray(quad_vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        /* Pass 3: ImGui Scientific Workstation & Vector Canvases */
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        /* World-Space Live Ecological Relationship Arcs (Predation, Symbiosis, Parasitism) */
        if (show_rel_arcs && sim.food_web.arc_count > 0U) {
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            for (uint32_t a = 0; a < sim.food_web.arc_count; ++a) {
                const eid_rel_arc_t& arc = sim.food_web.arcs[a];
                /* Skip arcs that wrap across the entire toroidal screen */
                if (std::fabs(arc.x1 - arc.x2) > sim.world.config.width * 0.4f ||
                    std::fabs(arc.y1 - arc.y2) > sim.world.config.height * 0.4f) {
                    continue;
                }
                eid_vec2_t p1 = eid_camera_world_to_screen(&cam, arc.x1, arc.y1);
                eid_vec2_t p2 = eid_camera_world_to_screen(&cam, arc.x2, arc.y2);
                ImU32 col = IM_COL32(255, 70, 95, 220);
                float thick = 2.0f;
                if (arc.type == EID_REL_SYMBIOSIS) {
                    col = IM_COL32(55, 240, 175, 195);
                    thick = 1.6f;
                } else if (arc.type == EID_REL_PARASITISM) {
                    col = IM_COL32(195, 95, 255, 200);
                    thick = 1.6f;
                }
                bg->AddLine(ImVec2(p1.x, p1.y), ImVec2(p2.x, p2.y), col, thick);
            }
        }

        /* World-Space Selected Organism HUD Reticle */
        if (eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
            uint32_t idx = selected.index;
            eid_vec2_t sc = eid_camera_world_to_screen(&cam, sim.organisms.pos_x[idx],
                                                       sim.organisms.pos_y[idx]);
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            float r_px = std::max(sim.organisms.body_size[idx] * 3.8f * cam.zoom, 10.0f);
            float sense_px = sim.organisms.sensory_radius[idx] * cam.zoom;
            bg->AddCircle(ImVec2(sc.x, sc.y), sense_px, IM_COL32(60, 220, 200, 55), 48, 1.0f);
            bg->AddCircle(ImVec2(sc.x, sc.y), r_px, IM_COL32(80, 245, 220, 230), 24, 1.8f);
            eid_vec2_t tip = eid_camera_world_to_screen(
                &cam, sim.organisms.pos_x[idx] + sim.organisms.vel_x[idx] * 0.4f,
                sim.organisms.pos_y[idx] + sim.organisms.vel_y[idx] * 0.4f);
            bg->AddLine(ImVec2(sc.x, sc.y), ImVec2(tip.x, tip.y), IM_COL32(140, 255, 240, 210),
                        1.6f);

            uint32_t tgt = sim.hunt_target[idx];
            if (tgt != EIDOLON_INVALID_INDEX && tgt < sim.organisms.high_water &&
                sim.organisms.pool.alive[tgt]) {
                eid_vec2_t ts = eid_camera_world_to_screen(&cam, sim.organisms.pos_x[tgt],
                                                           sim.organisms.pos_y[tgt]);
                bg->AddLine(ImVec2(sc.x, sc.y), ImVec2(ts.x, ts.y), IM_COL32(255, 85, 110, 180),
                            1.5f);
            }
        }

        /* Left Panel */
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(325, 650), ImGuiCond_FirstUseEver);
        ImGui::Begin("Eidolon Biosphere Lab");
        if (ImGui::Button(sim.paused ? "Resume" : "Pause", ImVec2(85, 0)))
            sim.paused = !sim.paused;
        ImGui::SameLine();
        if (ImGui::Button("Step", ImVec2(60, 0))) {
            bool wp = sim.paused;
            sim.paused = false;
            eid_simulation_step(&sim);
            sim.paused = wp;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(65, 0))) {
            eid_simulation_reset(&sim);
            hist_herb.clear();
            hist_pred.clear();
            hist_scav.clear();
            hist_inf.clear();
            hist_entropy.clear();
            hist_muller.clear();
            hist_phase_h.clear();
            hist_phase_p.clear();
            selected = eid_handle_invalid();
            selected_org_id = 0ULL;
            highlight_species_id = 0U;
            elev_dirty = true;
            fields_dirty = true;
        }
        ImGui::SliderInt("Ticks/Frame", &ticks_per_frame, 1, 16);
        ImGui::Checkbox("60 FPS Frame Budget", &frame_budget_60fps);
        if (ImGui::SliderInt("Worker Threads", &worker_threads, 1, (int)max_cores)) {
            eid_simulation_set_threads(&sim, (uint32_t)worker_threads);
        }

        ImGui::SeparatorText("Interactive World Tool");
        int t_int = (int)tool;
        ImGui::RadioButton("Inspect", &t_int, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Food", &t_int, 1);
        ImGui::SameLine();
        ImGui::RadioButton("Toxicity", &t_int, 2);
        ImGui::RadioButton("Herbivore", &t_int, 3);
        ImGui::SameLine();
        ImGui::RadioButton("Predator", &t_int, 4);
        ImGui::SameLine();
        ImGui::RadioButton("Scavenger", &t_int, 5);
        ImGui::RadioButton("Symbiont", &t_int, 6);
        ImGui::SameLine();
        ImGui::RadioButton("Parasite", &t_int, 7);
        ImGui::SameLine();
        ImGui::RadioButton("Aquatic", &t_int, 8);
        tool = (WorldTool)t_int;
        ImGui::SliderFloat("Brush Radius", &brush_radius, 6.0f, 64.0f);

        ImGui::SeparatorText("Biological Realism Rules");
        ImGui::Checkbox("Sexual Diploid", &sim.config.sexual_reproduction);
        ImGui::SameLine();
        ImGui::Checkbox("Pathogens", &sim.config.pathogens_enabled);
        ImGui::Checkbox("Predation", &sim.config.predation_enabled);
        ImGui::SameLine();
        ImGui::Checkbox("Pheromones", &sim.config.pheromones_enabled);
        ImGui::Checkbox("Seasons/Light", &sim.config.seasons_enabled);
        ImGui::SameLine();
        ImGui::Checkbox("Neural Brains", &sim.config.use_neural_brains);
        ImGui::Checkbox("Mutation", &sim.config.mutation_enabled);
        ImGui::SameLine();
        ImGui::Checkbox("Recycling", &sim.config.recycling_enabled);

        ImGui::SeparatorText("Visuals, Bloom & Layers");
        const char* vis_names[] = {"Natural",  "Species",   "Genetic Sim", "Energy",
                                   "Density",  "Resources", "Chemicals",   "Temperature",
                                   "Toxicity", "Behaviour", "Lineage",     "Predator/Prey"};
        ImGui::Combo("Mode", &vis_mode, vis_names, 12);
        ImGui::SliderFloat("Bloom Glow", &bloom_intensity, 0.0f, 1.5f);
        ImGui::SliderFloat("Plants/Nutrients", &w_nutrient, 0.0f, 1.0f);
        ImGui::SliderFloat("Carrion", &w_carrion, 0.0f, 1.0f);
        ImGui::SliderFloat("Toxicity", &w_toxicity, 0.0f, 1.0f);
        ImGui::SliderFloat("Pheromones", &w_pheromone, 0.0f, 1.0f);
        ImGui::SliderFloat("Temperature", &w_temperature, 0.0f, 1.0f);
        ImGui::Checkbox("Show Mutation Tree Window", &show_phylo_tree);
        ImGui::Checkbox("Show Deep Family Tree", &show_family_tree);
        ImGui::Checkbox("Show Relationship Arcs", &show_rel_arcs);
        if (gpu_ctx != nullptr) {
            ImGui::Checkbox("GPU Compute Fields (GL 4.5)", &sim.config.gpu_compute_fields);
            if (ImGui::Button("Run 500k GPU Compute Bench")) {
                gpu_bench = eid_gpu_compute_run_500k_bench(gpu_ctx);
            }
            if (gpu_bench.ok) {
                ImGui::Text("GPU 524k cells: %.2fms | 524k orgs: %.2fms", gpu_bench.field_ms,
                            gpu_bench.density_ms);
            }
        }

        ImGui::SeparatorText("Environmental Disturbances");
        if (ImGui::Button("Collapse -50%"))
            eid_disturbance_apply(&sim, EID_DISTURB_RESOURCE_COLLAPSE, 0.50f);
        ImGui::SameLine();
        if (ImGui::Button("Influx +50%"))
            eid_disturbance_apply(&sim, EID_DISTURB_NUTRIENT_INFLUX, 0.50f);
        if (ImGui::Button("Heat Wave +5C"))
            eid_disturbance_apply(&sim, EID_DISTURB_TEMP_SHIFT, 5.0f);

        ImGui::SeparatorText("Checkpoints & Live SQLite");
        if (ImGui::Button("Save Checkpoint")) {
            eid_status_t st = eid_checkpoint_save(&sim, "eidolon_save.eid");
            std::snprintf(status_msg, sizeof(status_msg), "Save: %s", eid_status_str(st));
        }
        ImGui::SameLine();
        if (ImGui::Button("Load Checkpoint")) {
            eid_simulation_t loaded;
            eid_status_t st = eid_checkpoint_load(&loaded, "eidolon_save.eid");
            if (st == EID_OK) {
                eid_simulation_destroy(&sim);
                sim = loaded;
                selected = eid_handle_invalid();
            }
            std::snprintf(status_msg, sizeof(status_msg), "Load: %s", eid_status_str(st));
        }
        if (eid_sqlite_is_supported()) {
            ImGui::InputText("SQLite DB", db_file_buf, sizeof(db_file_buf));
            if (ImGui::Button(db_recording ? "Stop SQLite Stream" : "Stream to SQLite")) {
                if (db_recording) {
                    eid_sqlite_store_close(db_store);
                    db_store = nullptr;
                    db_recording = false;
                    std::snprintf(status_msg, sizeof(status_msg), "SQLite stream stopped");
                } else {
                    eid_status_t st = eid_sqlite_store_open(&db_store, db_file_buf, "gui_live");
                    db_recording = (st == EID_OK);
                    std::snprintf(status_msg, sizeof(status_msg), "SQLite: %s", eid_status_str(st));
                }
            }
        }
        ImGui::TextDisabled("%s | RMB: Pan | Wheel: Zoom", status_msg);
        ImGui::End();

        /* Interactive Mutation Tree & Deep Family Tree Windows */
        draw_mutation_tree_window(&sim.species, sim.stats.tick, highlight_species_id,
                                  &show_phylo_tree);
        draw_deep_family_tree_window(&sim, selected, selected_org_id, &show_family_tree);

        /* Right Panel: Inspector + Family Tree Pedigree */
        ImGui::SetNextWindowPos(ImVec2((float)fb_w - 348.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(336, 650), ImGuiCond_FirstUseEver);
        ImGui::Begin("Inspector & Family Tree");
        if (ImGui::CollapsingHeader("Organism Inspector", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
                uint32_t idx = selected.index;
                ImGui::Checkbox("Follow with Camera", &follow_selected);
                ImGui::Text("ID: %llu | Species: #%u | Gen: %u",
                            (unsigned long long)sim.organisms.id[idx],
                            sim.organisms.species_id[idx], sim.organisms.generation[idx]);
                ImGui::Text("Stage: %s | %s | %s",
                            eid_life_stage_str(sim.organisms.life_stage[idx]),
                            behaviour_name(sim.organisms.behaviour[idx]),
                            sim.organisms.infected[idx] ? "INFECTED" : "Healthy");
                ImGui::Text(
                    "Born: t=%llu | Age: %.1fs / %.0fs | %s",
                    (unsigned long long)sim.organisms.birth_tick[idx], sim.organisms.age[idx],
                    sim.organisms.genomes[idx].genes[EID_GENE_LIFESPAN],
                    sim.organisms.genomes[idx].genes[EID_GENE_AQUATIC] >= 0.50f ? "Aquatic"
                                                                                : "Terrestrial");
                ImGui::Text("Growth: %.0f%% | Gut: %.2f | Armor: %.2f (+%.2f)",
                            sim.organisms.growth_stage[idx] * 100.0f, sim.organisms.gut_food[idx],
                            sim.organisms.genomes[idx].genes[EID_GENE_ARMOR],
                            sim.organisms.induced_armor[idx]);
                ImGui::Text("Acclimated Temp: %.1fC (Genetic: %.1fC)",
                            sim.organisms.acclimated_temp[idx],
                            sim.organisms.genomes[idx].genes[EID_GENE_OPTIMAL_TEMP]);
                ImGui::Text("Segments: %.1f | Fins: %.2f | FOV: %.0f deg | Synapses: %u/108",
                            sim.organisms.genomes[idx].genes[EID_GENE_SEGMENTS],
                            sim.organisms.genomes[idx].genes[EID_GENE_FIN_SIZE],
                            sim.organisms.genomes[idx].genes[EID_GENE_FOV_ANGLE] * 360.0f,
                            (unsigned)sim.organisms.brains[idx].active_synapses);
                const uint8_t ss = sim.organisms.sleep_state[idx];
                const float ap = sim.organisms.genomes[idx].genes[EID_GENE_ACTIVITY_PHASE];
                const char* sstr = (ss == 2U) ? "Torpor" : ((ss == 1U) ? "Sleeping" : "Awake");
                const char* nstr =
                    (ap < 0.35f) ? "Nocturnal" : ((ap > 0.65f) ? "Diurnal" : "Crepuscular");
                ImGui::Text("State: %s | Niche: %s", sstr, nstr);
                ImGui::Text("Memory: Food (%.0f,%.0f %.2f) | Danger (%.0f,%.0f %.2f)",
                            sim.organisms.mem_food_x[idx], sim.organisms.mem_food_y[idx],
                            sim.organisms.mem_food_val[idx], sim.organisms.mem_danger_x[idx],
                            sim.organisms.mem_danger_y[idx], sim.organisms.mem_danger_val[idx]);
                float e_frac =
                    sim.organisms.energy[idx] / std::max(sim.organisms.max_energy[idx], 1.0f);
                ImGui::ProgressBar(e_frac, ImVec2(-1, 0), "Energy");
                ImGui::ProgressBar(sim.organisms.health[idx], ImVec2(-1, 0), "Health");

                if (ImGui::TreeNode("Diploid Phenotype (33 Genes)")) {
                    for (int g = 0; g < EID_GENE_COUNT; ++g) {
                        const eid_gene_spec_t* sp = eid_gene_spec_get((eid_gene_id_t)g);
                        ImGui::Text("%-20s %.3f", sp->name, sim.organisms.genomes[idx].genes[g]);
                    }
                    ImGui::TreePop();
                }
            } else if (selected_org_id != 0ULL) {
                const eid_lineage_entry_t* dead_e = eid_lineage_find(&sim.lineage, selected_org_id);
                if (dead_e) {
                    ImGui::TextColored(ImVec4(0.96f, 0.35f, 0.42f, 1.0f),
                                       "[DECEASED] Org #%llu (Species #%u, Gen %u)",
                                       (unsigned long long)dead_e->id, dead_e->species_id,
                                       dead_e->generation);
                    uint64_t lived_ticks = (dead_e->death_tick >= dead_e->birth_tick)
                                               ? (dead_e->death_tick - dead_e->birth_tick)
                                               : 0ULL;
                    ImGui::Text("Born: t=%llu | Died: t=%llu (%llu ticks)",
                                (unsigned long long)dead_e->birth_tick,
                                (unsigned long long)dead_e->death_tick,
                                (unsigned long long)lived_ticks);
                    ImGui::Text("Cause of Death: %s", eid_death_cause_str(dead_e->death_cause));
                    ImGui::Text("Habitat: %s | OptT: %.1fC | Size: %.2f | Armor: %.2f",
                                dead_e->aquatic >= 0.50f ? "Aquatic" : "Terrestrial",
                                dead_e->optimal_temp, dead_e->body_size, dead_e->armor);
                } else {
                    ImGui::TextDisabled("Organism #%llu record rotated out of lineage buffer.",
                                        (unsigned long long)selected_org_id);
                }
            } else {
                ImGui::TextDisabled("Click an organism (Inspect mode) to inspect & trace family.");
            }
        }
        if (ImGui::CollapsingHeader("Family Tree (Pedigree)", ImGuiTreeNodeFlags_DefaultOpen)) {
            draw_family_pedigree(&sim, selected, selected_org_id);
        }
        ImGui::End();

        /* Bottom Panel: Scientific Figures Dock */
        ImGui::SetNextWindowPos(ImVec2(12, (float)fb_h - 224.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2((float)fb_w - 24.0f, 212.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Scientific Figures & Biosphere Analytics");
        ImGui::Text(
            "Tick: %llu | Pop: %u (H:%u P:%u S:%u Sym:%u Par:%u Inf:%u) | Sp: %u | O2:%.1f%% "
            "CO2:%.2f%% | Light:%.0f%% | Epoch#%u Sea:%.2f Volc:%.0f%% | Sim:%.1fms FPS:%.1f",
            (unsigned long long)sim.stats.tick, sim.stats.population, sim.stats.herbivore_count,
            sim.stats.predator_count, sim.stats.scavenger_count, sim.stats.symbiont_count,
            sim.stats.parasite_count, sim.stats.infected_count, sim.stats.active_species,
            sim.stats.oxygen * 100.0f, sim.stats.co2 * 100.0f, sim.stats.current_light * 100.0f,
            sim.stats.epoch_index, sim.stats.sea_level, sim.stats.volcanic_activity * 100.0f,
            last_sim_ms, ImGui::GetIO().Framerate);

        if (ImGui::BeginTabBar("FiguresTabBar")) {
            if (ImGui::BeginTabItem("1. Trophic Dynamics")) {
                ImVec2 sz = ImGui::GetContentRegionAvail();
                ImVec2 p0 = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(10, 14, 22, 220),
                                  3.0f);
                ImGui::InvisibleButton("trophic_plot", sz);

                if (hist_herb.size() >= 2) {
                    float max_y = 20.0f;
                    for (size_t i = 0; i < hist_herb.size(); ++i) {
                        max_y = std::max(
                            {max_y, hist_herb[i], hist_pred[i], hist_scav[i], hist_inf[i]});
                    }
                    auto plot_line = [&](const std::vector<float>& v, ImU32 col) {
                        for (size_t i = 1; i < v.size(); ++i) {
                            float x0 = p0.x + sz.x * ((float)(i - 1) / (float)(v.size() - 1));
                            float x1 = p0.x + sz.x * ((float)i / (float)(v.size() - 1));
                            float y0 = p0.y + sz.y - (v[i - 1] / max_y) * (sz.y - 8.0f) - 4.0f;
                            float y1 = p0.y + sz.y - (v[i] / max_y) * (sz.y - 8.0f) - 4.0f;
                            dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), col, 2.0f);
                        }
                    };
                    plot_line(hist_herb, IM_COL32(55, 225, 195, 240));
                    plot_line(hist_pred, IM_COL32(245, 72, 105, 240));
                    plot_line(hist_scav, IM_COL32(238, 165, 58, 240));
                    plot_line(hist_inf, IM_COL32(190, 250, 60, 220));
                }
                dl->AddText(ImVec2(p0.x + 8, p0.y + 4), IM_COL32(55, 225, 195, 240), "Herbivores");
                dl->AddText(ImVec2(p0.x + 92, p0.y + 4), IM_COL32(245, 72, 105, 240), "Predators");
                dl->AddText(ImVec2(p0.x + 170, p0.y + 4), IM_COL32(238, 165, 58, 240),
                            "Scavengers");
                dl->AddText(ImVec2(p0.x + 258, p0.y + 4), IM_COL32(190, 250, 60, 240), "Infected");
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("2. Muller Plot (Species)")) {
                ImVec2 sz = ImGui::GetContentRegionAvail();
                ImVec2 p0 = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(10, 14, 22, 220),
                                  3.0f);
                ImGui::InvisibleButton("muller_plot", sz);

                if (hist_muller.size() >= 2) {
                    float max_tot = 10.0f;
                    for (const auto& s : hist_muller) {
                        float tot = 0.0f;
                        for (float v : s)
                            tot += v;
                        if (tot > max_tot)
                            max_tot = tot;
                    }
                    for (size_t i = 1; i < hist_muller.size(); ++i) {
                        float x0 = p0.x + sz.x * ((float)(i - 1) / (float)(hist_muller.size() - 1));
                        float x1 = p0.x + sz.x * ((float)i / (float)(hist_muller.size() - 1));
                        float acc0 = 0.0f, acc1 = 0.0f;
                        for (int k = 0; k < 8; ++k) {
                            float v0 = hist_muller[i - 1][k];
                            float v1 = hist_muller[i][k];
                            if (v0 <= 0.0f && v1 <= 0.0f)
                                continue;
                            float y0_b = p0.y + sz.y - (acc0 / max_tot) * (sz.y - 6.0f);
                            float y0_t = p0.y + sz.y - ((acc0 + v0) / max_tot) * (sz.y - 6.0f);
                            float y1_b = p0.y + sz.y - (acc1 / max_tot) * (sz.y - 6.0f);
                            float y1_t = p0.y + sz.y - ((acc1 + v1) / max_tot) * (sz.y - 6.0f);
                            dl->AddQuadFilled(ImVec2(x0, y0_b), ImVec2(x1, y1_b), ImVec2(x1, y1_t),
                                              ImVec2(x0, y0_t),
                                              species_imgui_col(muller_species[k], 0.85f));
                            acc0 += v0;
                            acc1 += v1;
                        }
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("3. Lotka-Volterra Phase Portrait")) {
                ImVec2 sz = ImGui::GetContentRegionAvail();
                ImVec2 p0 = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(10, 14, 22, 220),
                                  3.0f);
                ImGui::InvisibleButton("phase_plot", sz);

                if (hist_phase_h.size() >= 2) {
                    float max_h = 40.0f, max_p = 40.0f;
                    double sum_h = 0.0, sum_p = 0.0;
                    for (size_t i = 0; i < hist_phase_h.size(); ++i) {
                        max_h = std::max(max_h, hist_phase_h[i]);
                        max_p = std::max(max_p, hist_phase_p[i]);
                        sum_h += (double)hist_phase_h[i];
                        sum_p += (double)hist_phase_p[i];
                    }
                    max_h *= 1.08f;
                    max_p *= 1.08f;
                    float eq_h = (float)(sum_h / (double)hist_phase_h.size());
                    float eq_p = (float)(sum_p / (double)hist_phase_p.size());

                    float pad_x = 18.0f, pad_y = 14.0f;
                    float pw = std::max(sz.x - pad_x * 2.0f, 20.0f);
                    float ph = std::max(sz.y - pad_y * 2.0f, 20.0f);

                    auto to_px = [&](float h, float p) -> ImVec2 {
                        return ImVec2(p0.x + pad_x + (h / max_h) * pw,
                                      p0.y + sz.y - pad_y - (p / max_p) * ph);
                    };

                    /* Equilibrium crosshair */
                    ImVec2 eq_pt = to_px(eq_h, eq_p);
                    dl->AddLine(ImVec2(eq_pt.x, p0.y + pad_y), ImVec2(eq_pt.x, p0.y + sz.y - pad_y),
                                IM_COL32(90, 120, 150, 90), 1.0f);
                    dl->AddLine(ImVec2(p0.x + pad_x, eq_pt.y), ImVec2(p0.x + sz.x - pad_x, eq_pt.y),
                                IM_COL32(90, 120, 150, 90), 1.0f);
                    dl->AddCircle(eq_pt, 4.0f, IM_COL32(160, 200, 230, 150), 12, 1.2f);

                    for (size_t i = 1; i < hist_phase_h.size(); ++i) {
                        ImVec2 a = to_px(hist_phase_h[i - 1], hist_phase_p[i - 1]);
                        ImVec2 b = to_px(hist_phase_h[i], hist_phase_p[i]);
                        float t = (float)i / (float)hist_phase_h.size();
                        int r = (int)(45 + 210 * t);
                        int g = (int)(110 + 135 * (1.0f - std::fabs(t - 0.5f) * 2.0f));
                        int bl = (int)(225 - 95 * t);
                        int al = (int)(75 + 180 * t);
                        dl->AddLine(a, b, IM_COL32(r, g, bl, al), 1.8f);

                        if ((i % 40U) == 0U) {
                            float dx = b.x - a.x, dy = b.y - a.y;
                            float len = std::sqrt(dx * dx + dy * dy);
                            if (len > 1.5f) {
                                dx /= len;
                                dy /= len;
                                ImVec2 p_l(b.x - dx * 6.0f - dy * 3.5f,
                                           b.y - dy * 6.0f + dx * 3.5f);
                                ImVec2 p_r(b.x - dx * 6.0f + dy * 3.5f,
                                           b.y - dy * 6.0f - dx * 3.5f);
                                dl->AddTriangleFilled(b, p_l, p_r, IM_COL32(r, g, bl, al));
                            }
                        }
                    }

                    ImVec2 head = to_px(hist_phase_h.back(), hist_phase_p.back());
                    dl->AddCircleFilled(head, 5.5f, IM_COL32(255, 95, 130, 255));
                    dl->AddCircle(head, 8.0f, IM_COL32(255, 220, 230, 200), 16, 1.4f);

                    char pbuf[128];
                    std::snprintf(pbuf, sizeof(pbuf),
                                  "X: Herbivores (%.0f) | Y: Predators (%.0f) | Eq: (H*=%.0f, "
                                  "P*=%.0f) | %zu pts",
                                  hist_phase_h.back(), hist_phase_p.back(), eq_h, eq_p,
                                  hist_phase_h.size());
                    dl->AddText(ImVec2(p0.x + 8, p0.y + 4), IM_COL32(195, 215, 235, 230), pbuf);
                } else {
                    dl->AddText(ImVec2(p0.x + 8, p0.y + 4), IM_COL32(180, 200, 220, 220),
                                "X: Herbivores | Y: Predators (collecting orbit...)");
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("4. Trait Radar & Diversity")) {
                ImVec2 sz = ImGui::GetContentRegionAvail();
                float radar_w = 210.0f;
                ImVec2 p0 = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                ImVec2 center(p0.x + radar_w * 0.5f, p0.y + sz.y * 0.5f);
                float rad = std::min(radar_w, sz.y) * 0.36f;

                const eid_gene_id_t axes[6] = {EID_GENE_MAX_SPEED,
                                               EID_GENE_BODY_SIZE,
                                               EID_GENE_ARMOR,
                                               EID_GENE_CAMOUFLAGE,
                                               EID_GENE_METABOLIC_EFFICIENCY,
                                               EID_GENE_FOOD_PREFERENCE};
                const char* ax_lbl[6] = {"Speed", "Size", "Armor", "Camo", "Eff", "Carn"};

                for (int ring = 1; ring <= 3; ++ring) {
                    dl->AddCircle(center, rad * ((float)ring / 3.0f), IM_COL32(40, 56, 72, 160), 6,
                                  1.0f);
                }

                ImVec2 pop_pts[6], sel_pts[6];
                bool has_sel = eid_entity_pool_is_valid(&sim.organisms.pool, selected);
                for (int k = 0; k < 6; ++k) {
                    float ang = -1.570796f + (float)k * (6.2831853f / 6.0f);
                    float cs = std::cos(ang), sn = std::sin(ang);
                    dl->AddLine(center, ImVec2(center.x + cs * rad, center.y + sn * rad),
                                IM_COL32(55, 75, 95, 180));
                    dl->AddText(ImVec2(center.x + cs * (rad + 14.0f) - 12.0f,
                                       center.y + sn * (rad + 14.0f) - 6.0f),
                                IM_COL32(180, 200, 220, 220), ax_lbl[k]);

                    float pm =
                        eid_genome_normalize_gene(axes[k], sim.analytics.trait_mean[axes[k]]);
                    pop_pts[k] = ImVec2(center.x + cs * rad * pm, center.y + sn * rad * pm);
                    if (has_sel) {
                        float sv = eid_genome_normalize_gene(
                            axes[k], sim.organisms.genomes[selected.index].genes[axes[k]]);
                        sel_pts[k] = ImVec2(center.x + cs * rad * sv, center.y + sn * rad * sv);
                    }
                }
                dl->AddPolyline(pop_pts, 6, IM_COL32(140, 170, 255, 220), ImDrawFlags_Closed, 1.8f);
                if (has_sel) {
                    dl->AddPolyline(sel_pts, 6, IM_COL32(55, 235, 205, 255), ImDrawFlags_Closed,
                                    2.2f);
                }

                ImGui::SetCursorScreenPos(ImVec2(p0.x + radar_w + 16.0f, p0.y));
                if (!hist_entropy.empty()) {
                    ImGui::PlotLines("##ent", hist_entropy.data(), (int)hist_entropy.size(), 0,
                                     "Shannon Species Entropy H", 0.0f, 3.5f,
                                     ImVec2(sz.x - radar_w - 24.0f, sz.y - 6.0f));
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("5. Food Web & Relationships")) {
                ImVec2 sz = ImGui::GetContentRegionAvail();
                ImVec2 p0 = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(p0, ImVec2(p0.x + sz.x, p0.y + sz.y), IM_COL32(10, 14, 22, 220),
                                  3.0f);
                ImGui::InvisibleButton("foodweb_canvas", sz);

                /* Collect up to 16 active species for circular food-web layout */
                uint32_t act_ids[16];
                uint32_t act_cnt = 0U;
                ImVec2 act_pos[16];
                for (uint32_t i = 0; i < sim.species.count && act_cnt < 16U; ++i) {
                    if (!sim.species.records[i].extinct &&
                        sim.species.records[i].member_count > 0U) {
                        act_ids[act_cnt++] = sim.species.records[i].species_id;
                    }
                }

                ImVec2 center(p0.x + sz.x * 0.42f, p0.y + sz.y * 0.52f);
                float ring_r = std::min(sz.x * 0.32f, sz.y * 0.38f);
                for (uint32_t k = 0; k < act_cnt; ++k) {
                    float ang = -1.570796f + (float)k * (6.2831853f / (float)act_cnt);
                    act_pos[k] = ImVec2(center.x + std::cos(ang) * ring_r,
                                        center.y + std::sin(ang) * ring_r);
                }

                auto find_node = [&](uint32_t sid) -> int {
                    for (uint32_t k = 0; k < act_cnt; ++k) {
                        if (act_ids[k] == sid)
                            return (int)k;
                    }
                    return -1;
                };

                for (uint32_t e = 0; e < sim.food_web.edge_count; ++e) {
                    const eid_rel_edge_t& ed = sim.food_web.edges[e];
                    int s_idx = find_node(ed.src_species);
                    int d_idx = find_node(ed.dst_species);
                    if (s_idx < 0 || d_idx < 0)
                        continue;
                    ImU32 ecol = IM_COL32(245, 70, 95, 200);
                    if (ed.type == EID_REL_SYMBIOSIS)
                        ecol = IM_COL32(55, 235, 175, 200);
                    else if (ed.type == EID_REL_PARASITISM)
                        ecol = IM_COL32(190, 95, 255, 200);
                    float w = std::clamp(1.2f + std::sqrt(ed.strength) * 0.5f, 1.2f, 4.5f);
                    dl->AddLine(act_pos[s_idx], act_pos[d_idx], ecol, w);
                }

                for (uint32_t k = 0; k < act_cnt; ++k) {
                    const eid_species_record_t& rec = sim.species.records[act_ids[k] - 1U];
                    float nr =
                        std::clamp(5.0f + std::sqrt((float)rec.member_count) * 0.55f, 5.0f, 14.0f);
                    dl->AddCircleFilled(act_pos[k], nr, species_imgui_col(rec.species_id, 0.95f));
                    dl->AddCircle(act_pos[k], nr + 1.5f, IM_COL32(220, 240, 255, 160), 16, 1.0f);
                    char lbl[24];
                    std::snprintf(lbl, sizeof(lbl), "#%u (%u)", rec.species_id, rec.member_count);
                    dl->AddText(ImVec2(act_pos[k].x + nr + 3.0f, act_pos[k].y - 6.0f),
                                IM_COL32(210, 225, 240, 230), lbl);
                }

                float lx = p0.x + sz.x * 0.72f;
                dl->AddText(ImVec2(lx, p0.y + 8), IM_COL32(245, 70, 95, 240),
                            "Crimson: Predation (Pred -> Prey)");
                dl->AddText(ImVec2(lx, p0.y + 26), IM_COL32(55, 235, 175, 240),
                            "Emerald: Symbiosis (Cleaner <-> Host)");
                dl->AddText(ImVec2(lx, p0.y + 44), IM_COL32(190, 95, 255, 240),
                            "Violet: Parasitism (Parasite -> Host)");
                char sbuf[96];
                std::snprintf(
                    sbuf, sizeof(sbuf), "Active Edges: %u | Sym Events: %llu | Par Events: %llu",
                    sim.food_web.edge_count, (unsigned long long)sim.stats.symbiosis_events,
                    (unsigned long long)sim.stats.parasitism_events);
                dl->AddText(ImVec2(lx, p0.y + 68), IM_COL32(180, 200, 220, 220), sbuf);
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }
        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    eid_gpu_compute_destroy(gpu_ctx);
    if (db_store)
        eid_sqlite_store_close(db_store);
    for (uint32_t s = 0U; s < kInstSlots; ++s) {
        if (slot_fences[s] != nullptr)
            glDeleteSync(slot_fences[s]);
    }
    if (persistent_vbo) {
        glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
        glUnmapBuffer(GL_ARRAY_BUFFER);
    }
    glDeleteFramebuffers(1, &scene_fbo);
    glDeleteTextures(1, &scene_tex);
    glDeleteTextures(1, &tex_nutr);
    glDeleteTextures(1, &tex_tox);
    glDeleteTextures(1, &tex_pher);
    glDeleteTextures(1, &tex_temp);
    glDeleteTextures(1, &tex_carr);
    glDeleteTextures(1, &tex_elev);
    glDeleteTextures(1, &tex_plank);
    glDeleteTextures(1, &tex_microbes);
    glDeleteTextures(1, &tex_fruits);
    glDeleteTextures(1, &tex_density);
    glDeleteBuffers(1, &inst_vbo);
    glDeleteBuffers(1, &quad_vbo);
    glDeleteVertexArrays(1, &org_vao);
    glDeleteVertexArrays(1, &quad_vao);
    glDeleteProgram(field_prog);
    glDeleteProgram(org_prog);
    glDeleteProgram(bloom_prog);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    eid_render_snapshot_destroy(&snap);
    eid_simulation_destroy(&sim);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#else

#include <cstdio>

extern "C" int eid_gui_run(const eid_sim_config_t* /*initial_config*/,
                           const char* /*sqlite_path*/) {
    std::fprintf(
        stderr,
        "Eidolon was built without GUI support (use --headless, run, sweep, or benchmark).\n");
    return 1;
}

#endif
