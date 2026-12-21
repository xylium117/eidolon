#include "eidolon/ui/gui_app.h"

#ifdef EIDOLON_HAS_GUI

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "eidolon/behaviour/utility_ai.h"
#include "eidolon/ecology/disturbances.h"
#include "eidolon/persistence/checkpoint.h"
#include "eidolon/persistence/sqlite_store.h"
#include "eidolon/rendering/render_state.h"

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

uniform float u_nutrient_scale;
uniform float u_nutrient_w;
uniform float u_toxicity_w;
uniform float u_pheromone_w;
uniform float u_temperature_w;
uniform float u_carrion_w;
uniform float u_light;

vec3 nutrient_palette(float v) {
    v = clamp(v, 0.0, 1.0);
    vec3 c0 = vec3(0.032, 0.042, 0.058);
    vec3 c1 = vec3(0.045, 0.190, 0.210);
    vec3 c2 = vec3(0.110, 0.500, 0.440);
    vec3 c3 = vec3(0.460, 0.880, 0.720);
    if (v < 0.33) return mix(c0, c1, v / 0.33);
    if (v < 0.66) return mix(c1, c2, (v - 0.33) / 0.33);
    return mix(c2, c3, (v - 0.66) / 0.34);
}

void main() {
    float n  = clamp(texture(u_nutrient_tex, v_uv).r / max(u_nutrient_scale, 1e-4), 0.0, 1.0);
    float tx = clamp(texture(u_toxicity_tex, v_uv).r, 0.0, 1.0);
    float ph = clamp(texture(u_pheromone_tex, v_uv).r, 0.0, 1.0);
    float tp = clamp((texture(u_temperature_tex, v_uv).r - 4.0) / 32.0, 0.0, 1.0);
    float cr = clamp(texture(u_carrion_tex, v_uv).r / max(u_nutrient_scale * 0.5, 1e-4), 0.0, 1.0);
    float el = clamp(texture(u_elevation_tex, v_uv).r, 0.0, 1.0);

    // Terrain base: deep water basins vs elevated plateaus
    vec3 terrain = mix(vec3(0.024, 0.046, 0.072), vec3(0.055, 0.062, 0.070), smoothstep(0.20, 0.78, el));
    float contour = abs(fract(el * 10.0) - 0.5);
    terrain += vec3(0.035, 0.050, 0.060) * smoothstep(0.04, 0.0, contour);

    vec3 col = mix(terrain, nutrient_palette(n), clamp(u_nutrient_w, 0.0, 1.0) * 0.82);
    col += vec3(0.84, 0.52, 0.16) * cr * clamp(u_carrion_w, 0.0, 1.0) * 0.75;
    col += vec3(0.78, 0.18, 0.48) * tx * clamp(u_toxicity_w, 0.0, 1.0) * 0.80;
    col += vec3(0.28, 0.64, 0.98) * ph * clamp(u_pheromone_w, 0.0, 1.0) * 0.65;
    col += vec3(0.86, 0.40, 0.18) * max(tp - 0.45, 0.0) * clamp(u_temperature_w, 0.0, 1.0) * 0.45;

    // Day/night + seasonal sunlight modulation
    col *= (0.52 + 0.55 * clamp(u_light, 0.15, 1.0));

    // Subtle scientific grid
    vec2 g = abs(fract(v_uv * 16.0 - 0.5) - 0.5) / max(fwidth(v_uv * 16.0), 1e-4);
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    col += vec3(0.10, 0.15, 0.21) * line * 0.22;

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

void main() {
    float speed = length(i_vel);
    vec2 fwd = (speed > 1e-4) ? (i_vel / speed) : vec2(1.0, 0.0);
    vec2 right = vec2(-fwd.y, fwd.x);
    float stretch = 1.0 + clamp(speed * 0.012, 0.0, 0.48);
    vec2 local = vec2(a_quad_pos.x * stretch, a_quad_pos.y) * max(i_radius, 1.5) * 1.50;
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

uniform float u_time;
uniform int u_vis_mode;

out vec4 frag_colour;

float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1e-5), 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

vec3 species_colour(float h) {
    vec3 a = vec3(0.46, 0.54, 0.60);
    vec3 b = vec3(0.40, 0.42, 0.36);
    vec3 d = vec3(0.48, 0.22, 0.05);
    return a + b * cos(6.2831853 * (h + d));
}

void main() {
    vec2 p = v_uv;
    float wag = 0.055 * sin(u_time * 5.0 + p.x * 6.0 + v_hue * 25.0);
    float head = length(p - vec2(0.18, 0.0)) - (0.44 + 0.03 * wag);
    float tail = length(p + vec2(0.28, wag)) - 0.27;
    float body = smin(head, tail, 0.24);
    if (body > 0.26) discard;

    float membrane = smoothstep(0.03, -0.05, body);
    float glow = exp(-max(body, 0.0) * 12.0) * (0.28 + 0.55 * v_energy);
    float nucleus = smoothstep(0.18, 0.05, length(p - vec2(0.14, 0.0)) - 0.13);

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
    }

    // Trophic rim + armor chitin highlight
    vec3 trophic_rim = mix(vec3(0.22, 0.92, 0.80), vec3(0.98, 0.26, 0.42), clamp(v_pref * 1.5, 0.0, 1.0));
    vec3 armor_col = mix(trophic_rim, vec3(0.88, 0.92, 0.98), clamp(v_armor, 0.0, 1.0));

    vec3 core = base * (0.55 + 0.45 * v_energy);
    core = mix(core, vec3(0.92, 0.98, 1.0), nucleus * 0.45 * v_energy);

    float rim_thick = -0.07 - 0.07 * v_armor;
    float rim = smoothstep(0.03, -0.02, body) - smoothstep(rim_thick, rim_thick - 0.05, body);

    // Pulsing chartreuse infection aura when carrying a Red Queen pathogen
    float pulse = 0.65 + 0.35 * sin(u_time * 9.0);
    vec3 infect_glow = vec3(0.74, 0.98, 0.22) * v_infected * pulse * glow * 0.95;

    vec3 col = core * membrane + armor_col * rim * (0.55 + 0.45 * v_health) + base * glow * 0.42 + infect_glow;
    float alpha = clamp(membrane * 0.93 + glow * 0.55 + v_infected * glow * 0.40, 0.0, 1.0);
    frag_colour = vec4(col, alpha);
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

const char* behaviour_name(uint8_t b) {
    switch (b) {
        case EID_EXT_WANDER: return "Wander";
        case EID_EXT_FORAGE: return "Forage";
        case EID_EXT_REST: return "Rest";
        case EID_EXT_REPRODUCE: return "Reproduce";
        case EID_EXT_FLEE: return "Flee";
        case EID_EXT_HUNT: return "Hunt";
        case EID_EXT_FOLLOW_SIGNAL: return "Follow Signal";
        default: return "Unknown";
    }
}

void draw_species_node(const eid_species_registry_t* reg, uint32_t parent_id, bool show_extinct, int depth) {
    if (depth > 8) return;
    for (uint32_t i = 0; i < reg->count; ++i) {
        const eid_species_record_t& r = reg->records[i];
        if (r.parent_species_id != parent_id) continue;
        if (r.extinct && !show_extinct) continue;

        char label[128];
        if (r.extinct) {
            std::snprintf(label, sizeof(label), "Species #%u [extinct t=%llu, peak=%u]",
                          r.species_id, (unsigned long long)r.extinct_tick, r.peak_count);
        } else {
            std::snprintf(label, sizeof(label), "Species #%u (n=%u, peak=%u, t0=%llu)",
                          r.species_id, r.member_count, r.peak_count, (unsigned long long)r.origin_tick);
        }

        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
        ImGui::PushStyleColor(ImGuiCol_Text, r.extinct ? ImVec4(0.55f, 0.58f, 0.62f, 1.0f)
                                                       : ImVec4(0.32f, 0.92f, 0.82f, 1.0f));
        bool open = ImGui::TreeNodeEx((void*)(uintptr_t)r.species_id, flags, "%s", label);
        ImGui::PopStyleColor();
        if (open) {
            draw_species_node(reg, r.species_id, show_extinct, depth + 1);
            ImGui::TreePop();
        }
    }
}

enum class WorldTool {
    Inspect = 0,
    PaintFood = 1,
    DropToxicity = 2,
    SpawnHerbivore = 3,
    SpawnPredator = 4,
    SpawnScavenger = 5
};

struct GuiInputState {
    eid_camera_t* cam = nullptr;
    bool panning = false;
    double last_x = 0.0;
    double last_y = 0.0;
};

void scroll_callback(GLFWwindow* win, double /*xoff*/, double yoff) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    auto* st = static_cast<GuiInputState*>(glfwGetWindowUserPointer(win));
    if (!st || !st->cam) return;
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
    s.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.065f, 0.082f, 0.92f);
    s.Colors[ImGuiCol_TitleBg] = ImVec4(0.045f, 0.055f, 0.072f, 1.0f);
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

    GLFWwindow* window = glfwCreateWindow(1480, 880, "Eidolon — Evolutionary Biosphere Research Workstation", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create OpenGL 4.5 GLFW window.\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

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
    eid_simulation_t sim;
    if (eid_simulation_init(&sim, &cfg) != EID_OK) {
        std::fprintf(stderr, "Failed to initialize simulation.\n");
        return 1;
    }

    eid_render_snapshot_t snap;
    eid_render_snapshot_init(&snap, cfg.max_population);

    eid_camera_t cam;
    eid_camera_init(&cam, sim.world.config.width, sim.world.config.height, 1480.0f, 880.0f);
    GuiInputState input_st;
    input_st.cam = &cam;
    glfwSetWindowUserPointer(window, &input_st);
    glfwSetScrollCallback(window, scroll_callback);

    GLuint field_prog = link_program(kFieldVertSrc, kFieldFragSrc);
    GLuint org_prog = link_program(kOrgVertSrc, kOrgFragSrc);

    const float quad_verts[12] = {
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,
        -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f
    };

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
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(cfg.max_population * sizeof(eid_organism_instance_t)), nullptr, GL_STREAM_DRAW);
    GLsizei stride = (GLsizei)sizeof(eid_organism_instance_t);
    glEnableVertexAttribArray(1);  glVertexAttribPointer(1,  2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, pos_x));       glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);  glVertexAttribPointer(2,  2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, vel_x));       glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);  glVertexAttribPointer(3,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, radius));      glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);  glVertexAttribPointer(4,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, energy_norm)); glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);  glVertexAttribPointer(5,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, health));      glVertexAttribDivisor(5, 1);
    glEnableVertexAttribArray(6);  glVertexAttribPointer(6,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, species_hue)); glVertexAttribDivisor(6, 1);
    glEnableVertexAttribArray(7);  glVertexAttribPointer(7,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, food_pref));   glVertexAttribDivisor(7, 1);
    glEnableVertexAttribArray(8);  glVertexAttribPointer(8,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, behaviour));   glVertexAttribDivisor(8, 1);
    glEnableVertexAttribArray(9);  glVertexAttribPointer(9,  1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, armor));       glVertexAttribDivisor(9, 1);
    glEnableVertexAttribArray(10); glVertexAttribPointer(10, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, infected));    glVertexAttribDivisor(10, 1);

    uint32_t gw = sim.world.config.grid_width;
    uint32_t gh = sim.world.config.grid_height;
    GLuint tex_nutr = create_field_texture(gw, gh);
    GLuint tex_tox  = create_field_texture(gw, gh);
    GLuint tex_pher = create_field_texture(gw, gh);
    GLuint tex_temp = create_field_texture(gw, gh);
    GLuint tex_carr = create_field_texture(gw, gh);
    GLuint tex_elev = create_field_texture(gw, gh);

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
    int vis_mode = (int)EID_VIS_SPECIES;
    float w_nutrient = 0.85f;
    float w_carrion = 0.90f;
    float w_toxicity = 0.85f;
    float w_pheromone = 0.70f;
    float w_temperature = 0.0f;
    WorldTool tool = WorldTool::Inspect;
    float brush_radius = 22.0f;
    eid_handle_t selected = eid_handle_invalid();
    bool follow_selected = false;
    bool show_extinct_species = false;
    char status_msg[128] = "Ready";

    constexpr size_t kHistMax = 240;
    std::vector<float> hist_pop, hist_pred, hist_species, hist_entropy;
    hist_pop.reserve(kHistMax);
    hist_pred.reserve(kHistMax);
    hist_species.reserve(kHistMax);
    hist_entropy.reserve(kHistMax);

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        int fb_w = 1480, fb_h = 880;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        if (fb_w < 1) fb_w = 1;
        if (fb_h < 1) fb_h = 1;
        cam.viewport_w = (float)fb_w;
        cam.viewport_h = (float)fb_h;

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
                    selected = eid_pick_organism(&sim.organisms, wp.x, wp.y, 12.0f / std::max(cam.zoom, 0.25f));
                } else if (tool == WorldTool::PaintFood) {
                    eid_world_paint_nutrient(&sim.world, wp.x, wp.y, brush_radius, 4.0f);
                } else if (tool == WorldTool::DropToxicity) {
                    eid_world_paint_toxicity(&sim.world, wp.x, wp.y, brush_radius, 0.25f);
                } else if (tool == WorldTool::SpawnHerbivore) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 0);
                } else if (tool == WorldTool::SpawnPredator) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 1);
                } else if (tool == WorldTool::SpawnScavenger) {
                    (void)eid_simulation_spawn_guild(&sim, wp.x, wp.y, 2);
                }
            }
        }

        if (!sim.paused) {
            for (int s = 0; s < ticks_per_frame; ++s) {
                eid_simulation_step(&sim);
                if (db_recording && db_store && (sim.stats.tick % 20ULL) == 0ULL) {
                    (void)eid_sqlite_store_record_snapshot(db_store, &sim);
                }
            }
            if (hist_pop.size() >= kHistMax) {
                hist_pop.erase(hist_pop.begin());
                hist_pred.erase(hist_pred.begin());
                hist_species.erase(hist_species.begin());
                hist_entropy.erase(hist_entropy.begin());
            }
            hist_pop.push_back((float)sim.stats.population);
            hist_pred.push_back((float)sim.stats.predator_count);
            hist_species.push_back((float)sim.stats.active_species);
            hist_entropy.push_back(sim.stats.species_entropy);
        }

        if (follow_selected && eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
            cam.center_x = sim.organisms.pos_x[selected.index];
            cam.center_y = sim.organisms.pos_y[selected.index];
        }

        /* Upload 6 dynamic environmental field textures */
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex_nutr);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.nutrients);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, tex_tox);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.toxicity);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, tex_pher);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.pheromone);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, tex_temp);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.temperature);
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, tex_carr);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.carrion);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, tex_elev);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT, sim.world.elevation);

        uint32_t inst_count = eid_render_snapshot_build(&snap, &sim.organisms, sim.stats.tick, (eid_vis_mode_t)vis_mode);
        glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
        if (inst_count > 0U) {
            glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(inst_count * sizeof(eid_organism_instance_t)), snap.instances);
        }

        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.020f, 0.026f, 0.038f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        float t_sec = (float)glfwGetTime();
        glUseProgram(field_prog);
        glUniform4f(glGetUniformLocation(field_prog, "u_world_rect"), 0.0f, 0.0f, sim.world.config.width, sim.world.config.height);
        glUniform4f(glGetUniformLocation(field_prog, "u_cam"), cam.center_x, cam.center_y, cam.zoom, t_sec);
        glUniform2f(glGetUniformLocation(field_prog, "u_viewport"), cam.viewport_w, cam.viewport_h);
        glUniform1f(glGetUniformLocation(field_prog, "u_nutrient_scale"), sim.world.config.max_cell_nutrient);
        glUniform1f(glGetUniformLocation(field_prog, "u_nutrient_w"), w_nutrient);
        glUniform1f(glGetUniformLocation(field_prog, "u_toxicity_w"), w_toxicity);
        glUniform1f(glGetUniformLocation(field_prog, "u_pheromone_w"), w_pheromone);
        glUniform1f(glGetUniformLocation(field_prog, "u_temperature_w"), w_temperature);
        glUniform1f(glGetUniformLocation(field_prog, "u_carrion_w"), w_carrion);
        glUniform1f(glGetUniformLocation(field_prog, "u_light"), sim.world.current_light);
        glBindVertexArray(quad_vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        if (inst_count > 0U) {
            glUseProgram(org_prog);
            glUniform4f(glGetUniformLocation(org_prog, "u_cam"), cam.center_x, cam.center_y, cam.zoom, t_sec);
            glUniform2f(glGetUniformLocation(org_prog, "u_viewport"), cam.viewport_w, cam.viewport_h);
            glUniform1f(glGetUniformLocation(org_prog, "u_time"), t_sec);
            glUniform1i(glGetUniformLocation(org_prog, "u_vis_mode"), vis_mode);
            glBindVertexArray(org_vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)inst_count);
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        /* 1. Left Panel */
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(325, 650), ImGuiCond_FirstUseEver);
        ImGui::Begin("Eidolon Biosphere Lab");
        if (ImGui::Button(sim.paused ? "Resume" : "Pause", ImVec2(90, 0))) sim.paused = !sim.paused;
        ImGui::SameLine();
        if (ImGui::Button("Step", ImVec2(65, 0))) {
            bool wp = sim.paused; sim.paused = false; eid_simulation_step(&sim); sim.paused = wp;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(70, 0))) {
            eid_simulation_reset(&sim);
            hist_pop.clear(); hist_pred.clear(); hist_species.clear(); hist_entropy.clear();
            selected = eid_handle_invalid();
        }
        ImGui::SliderInt("Ticks/Frame", &ticks_per_frame, 1, 16);
        if (ImGui::SliderInt("Worker Threads", &worker_threads, 1, 8)) {
            eid_simulation_set_threads(&sim, (uint32_t)worker_threads);
        }

        ImGui::SeparatorText("Interactive World Tool");
        int t_int = (int)tool;
        ImGui::RadioButton("Inspect", &t_int, 0); ImGui::SameLine();
        ImGui::RadioButton("Food", &t_int, 1); ImGui::SameLine();
        ImGui::RadioButton("Toxicity", &t_int, 2);
        ImGui::RadioButton("Herbivore", &t_int, 3); ImGui::SameLine();
        ImGui::RadioButton("Predator", &t_int, 4); ImGui::SameLine();
        ImGui::RadioButton("Scavenger", &t_int, 5);
        tool = (WorldTool)t_int;
        ImGui::SliderFloat("Brush Radius", &brush_radius, 6.0f, 64.0f);

        ImGui::SeparatorText("Biological Realism Rules");
        ImGui::Checkbox("Sexual Diploid", &sim.config.sexual_reproduction); ImGui::SameLine();
        ImGui::Checkbox("Pathogens", &sim.config.pathogens_enabled);
        ImGui::Checkbox("Predation", &sim.config.predation_enabled); ImGui::SameLine();
        ImGui::Checkbox("Pheromones", &sim.config.pheromones_enabled);
        ImGui::Checkbox("Seasons/Light", &sim.config.seasons_enabled); ImGui::SameLine();
        ImGui::Checkbox("Neural Brains", &sim.config.use_neural_brains);
        ImGui::Checkbox("Mutation", &sim.config.mutation_enabled); ImGui::SameLine();
        ImGui::Checkbox("Recycling", &sim.config.recycling_enabled);

        ImGui::SeparatorText("Visualization & Field Layers");
        const char* vis_names[] = {
            "Natural", "Species", "Genetic Sim", "Energy", "Density", "Resources",
            "Chemicals", "Temperature", "Toxicity", "Behaviour", "Lineage", "Predator/Prey"
        };
        ImGui::Combo("Mode", &vis_mode, vis_names, 12);
        ImGui::SliderFloat("Plants/Nutrients", &w_nutrient, 0.0f, 1.0f);
        ImGui::SliderFloat("Carrion", &w_carrion, 0.0f, 1.0f);
        ImGui::SliderFloat("Toxicity", &w_toxicity, 0.0f, 1.0f);
        ImGui::SliderFloat("Pheromones", &w_pheromone, 0.0f, 1.0f);
        ImGui::SliderFloat("Temperature", &w_temperature, 0.0f, 1.0f);

        ImGui::SeparatorText("Environmental Disturbances");
        if (ImGui::Button("Collapse -50%")) eid_disturbance_apply(&sim, EID_DISTURB_RESOURCE_COLLAPSE, 0.50f);
        ImGui::SameLine();
        if (ImGui::Button("Influx +50%")) eid_disturbance_apply(&sim, EID_DISTURB_NUTRIENT_INFLUX, 0.50f);
        if (ImGui::Button("Heat Wave +5C")) eid_disturbance_apply(&sim, EID_DISTURB_TEMP_SHIFT, 5.0f);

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

        /* 2. Right Panel */
        ImGui::SetNextWindowPos(ImVec2((float)fb_w - 342.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(330, 650), ImGuiCond_FirstUseEver);
        ImGui::Begin("Inspector & Phylogeny");
        if (ImGui::CollapsingHeader("Organism Inspector", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
                uint32_t idx = selected.index;
                ImGui::Checkbox("Follow with Camera", &follow_selected);
                ImGui::Text("ID: %llu | Parents: %llu & %llu",
                            (unsigned long long)sim.organisms.id[idx],
                            (unsigned long long)sim.organisms.parent_id[idx],
                            (unsigned long long)sim.organisms.parent_b_id[idx]);
                ImGui::Text("Species: #%u | Gen: %u | Offspring: %u",
                            sim.organisms.species_id[idx], sim.organisms.generation[idx],
                            sim.organisms.offspring_count[idx]);
                ImGui::Text("Behaviour: %s | Age: %.1fs | %s",
                            behaviour_name(sim.organisms.behaviour[idx]), sim.organisms.age[idx],
                            sim.organisms.infected[idx] ? "INFECTED" : "Healthy");
                ImGui::Text("Growth: %.0f%% | Gut: %.2f | OptT: %.1fC",
                            sim.organisms.growth_stage[idx] * 100.0f,
                            sim.organisms.gut_food[idx],
                            sim.organisms.genomes[idx].genes[EID_GENE_OPTIMAL_TEMP]);
                float e_frac = sim.organisms.energy[idx] / std::max(sim.organisms.max_energy[idx], 1.0f);
                ImGui::ProgressBar(e_frac, ImVec2(-1, 0), "Energy");
                ImGui::ProgressBar(sim.organisms.health[idx], ImVec2(-1, 0), "Health");

                if (ImGui::TreeNode("Diploid Phenotype (24 Genes)")) {
                    for (int g = 0; g < EID_GENE_COUNT; ++g) {
                        const eid_gene_spec_t* sp = eid_gene_spec_get((eid_gene_id_t)g);
                        ImGui::Text("%-20s %.3f", sp->name, sim.organisms.genomes[idx].genes[g]);
                    }
                    ImGui::TreePop();
                }
            } else {
                ImGui::TextDisabled("Click an organism (Inspect mode) to view state & 24 genes.");
            }
        }

        if (ImGui::CollapsingHeader("Phylogenetic Species Tree", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Show Extinct", &show_extinct_species);
            ImGui::Text("Active: %u | Total: %u | Entropy H=%.3f",
                        sim.stats.active_species, sim.stats.total_species, sim.stats.species_entropy);
            ImGui::BeginChild("SpeciesTreeChild", ImVec2(0, 260), true);
            draw_species_node(&sim.species, 0U, show_extinct_species, 0);
            ImGui::EndChild();
        }
        ImGui::End();

        /* 3. Bottom Panel */
        ImGui::SetNextWindowPos(ImVec2(12, (float)fb_h - 206.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2((float)fb_w - 24.0f, 194.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Biosphere & Coexistence Dashboard");
        ImGui::Text(
            "Tick: %llu | Pop: %u (Herb: %u, Pred: %u, Scav: %u, Inf: %u) | Species: %u | SexBirths: %llu/%llu | Light: %.0f%% | Season dT: %+.1fC | FPS: %.1f",
            (unsigned long long)sim.stats.tick,
            sim.stats.population, sim.stats.herbivore_count, sim.stats.predator_count,
            sim.stats.scavenger_count, sim.stats.infected_count, sim.stats.active_species,
            (unsigned long long)sim.stats.sexual_births, (unsigned long long)sim.stats.total_births,
            sim.stats.current_light * 100.0f, sim.stats.seasonal_temp_offset, ImGui::GetIO().Framerate
        );
        if (!hist_pop.empty()) {
            float w = (ImGui::GetContentRegionAvail().x - 24.0f) * 0.25f;
            ImGui::PlotLines("##pop", hist_pop.data(), (int)hist_pop.size(), 0, "Population", 0.0f, (float)sim.config.max_population, ImVec2(w, 118));
            ImGui::SameLine();
            ImGui::PlotLines("##pred", hist_pred.data(), (int)hist_pred.size(), 0, "Predators", 0.0f, (float)std::max<uint32_t>(sim.stats.population, 10U), ImVec2(w, 118));
            ImGui::SameLine();
            ImGui::PlotLines("##sp", hist_species.data(), (int)hist_species.size(), 0, "Active Species", 0.0f, 32.0f, ImVec2(w, 118));
            ImGui::SameLine();
            ImGui::PlotLines("##ent", hist_entropy.data(), (int)hist_entropy.size(), 0, "Shannon Entropy H", 0.0f, 3.5f, ImVec2(w, 118));
        }
        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    if (db_store) eid_sqlite_store_close(db_store);
    glDeleteTextures(1, &tex_nutr);
    glDeleteTextures(1, &tex_tox);
    glDeleteTextures(1, &tex_pher);
    glDeleteTextures(1, &tex_temp);
    glDeleteTextures(1, &tex_carr);
    glDeleteTextures(1, &tex_elev);
    glDeleteBuffers(1, &inst_vbo);
    glDeleteBuffers(1, &quad_vbo);
    glDeleteVertexArrays(1, &org_vao);
    glDeleteVertexArrays(1, &quad_vao);
    glDeleteProgram(field_prog);
    glDeleteProgram(org_prog);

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

extern "C" int eid_gui_run(const eid_sim_config_t* /*initial_config*/, const char* /*sqlite_path*/) {
    std::fprintf(stderr, "Eidolon was built without GUI support (use --headless, run, sweep, or benchmark).\n");
    return 1;
}

#endif
