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
uniform vec4 u_world_rect; // minx, miny, maxx, maxy
uniform vec4 u_cam;        // cx, cy, zoom, aspect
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

uniform float u_nutrient_scale;
uniform float u_nutrient_w;
uniform float u_toxicity_w;
uniform float u_pheromone_w;
uniform float u_temperature_w;

vec3 nutrient_palette(float v) {
    v = clamp(v, 0.0, 1.0);
    vec3 c0 = vec3(0.032, 0.040, 0.055);
    vec3 c1 = vec3(0.040, 0.180, 0.220);
    vec3 c2 = vec3(0.100, 0.480, 0.460);
    vec3 c3 = vec3(0.420, 0.860, 0.760);
    if (v < 0.33) return mix(c0, c1, v / 0.33);
    if (v < 0.66) return mix(c1, c2, (v - 0.33) / 0.33);
    return mix(c2, c3, (v - 0.66) / 0.34);
}

void main() {
    float n  = clamp(texture(u_nutrient_tex, v_uv).r / max(u_nutrient_scale, 1e-4), 0.0, 1.0);
    float tx = clamp(texture(u_toxicity_tex, v_uv).r, 0.0, 1.0);
    float ph = clamp(texture(u_pheromone_tex, v_uv).r, 0.0, 1.0);
    float tp = clamp((texture(u_temperature_tex, v_uv).r - 5.0) / 30.0, 0.0, 1.0);

    vec3 col = vec3(0.030, 0.036, 0.048);
    col = mix(col, nutrient_palette(n), clamp(u_nutrient_w, 0.0, 1.0));
    col += vec3(0.76, 0.18, 0.48) * tx * clamp(u_toxicity_w, 0.0, 1.0) * 0.80;
    col += vec3(0.28, 0.64, 0.98) * ph * clamp(u_pheromone_w, 0.0, 1.0) * 0.65;
    col += vec3(0.86, 0.40, 0.18) * max(tp - 0.45, 0.0) * clamp(u_temperature_w, 0.0, 1.0) * 0.45;

    // Subtle scientific grid
    vec2 g = abs(fract(v_uv * 16.0 - 0.5) - 0.5) / max(fwidth(v_uv * 16.0), 1e-4);
    float line = 1.0 - min(min(g.x, g.y), 1.0);
    col += vec3(0.11, 0.16, 0.22) * line * 0.25;

    frag_colour = vec4(col, 1.0);
}
)GLSL";

const char* kOrgVertSrc = R"GLSL(
#version 450 core
layout(location = 0) in vec2 a_quad_pos;

layout(location = 1) in vec2  i_world_pos;
layout(location = 2) in vec2  i_vel;
layout(location = 3) in float i_radius;
layout(location = 4) in float i_energy_norm;
layout(location = 5) in float i_health;
layout(location = 6) in float i_species_hue;
layout(location = 7) in float i_food_pref;
layout(location = 8) in float i_behaviour;

uniform vec4 u_cam;      // cx, cy, zoom, time
uniform vec2 u_viewport;

out vec2  v_uv;
out float v_energy;
out float v_health;
out float v_hue;
out float v_pref;
out float v_behav;

void main() {
    float speed = length(i_vel);
    vec2 fwd = (speed > 1e-4) ? (i_vel / speed) : vec2(1.0, 0.0);
    vec2 right = vec2(-fwd.y, fwd.x);
    float stretch = 1.0 + clamp(speed * 0.012, 0.0, 0.45);
    vec2 local = vec2(a_quad_pos.x * stretch, a_quad_pos.y) * max(i_radius, 1.6) * 1.45;
    vec2 world = i_world_pos + fwd * local.x + right * local.y;
    vec2 ndc = (world - u_cam.xy) * u_cam.z / (u_viewport * 0.5);

    v_uv = a_quad_pos;
    v_energy = i_energy_norm;
    v_health = i_health;
    v_hue = i_species_hue;
    v_pref = i_food_pref;
    v_behav = i_behaviour;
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
    float wobble = 0.04 * sin(u_time * 4.0 + p.x * 5.0 + v_hue * 25.0);
    float head = length(p - vec2(0.18, 0.0)) - (0.45 + wobble);
    float tail = length(p + vec2(0.24, wobble * 0.6)) - 0.30;
    float body = smin(head, tail, 0.24);
    if (body > 0.22) discard;

    float membrane = smoothstep(0.03, -0.05, body);
    float glow = exp(-max(body, 0.0) * 13.0) * (0.28 + 0.55 * v_energy);
    float nucleus = smoothstep(0.18, 0.05, length(p - vec2(0.14, 0.0)) - 0.14);

    vec3 base = species_colour(v_hue);
    if (u_vis_mode == 3) {
        base = mix(vec3(0.20, 0.24, 0.36), vec3(0.22, 0.96, 0.84), v_energy);
    } else if (u_vis_mode == 9) {
        // Behaviour colour coding
        int bi = int(v_behav + 0.5);
        if (bi == 4) base = vec3(0.98, 0.82, 0.24);      // Flee: amber
        else if (bi == 5) base = vec3(0.96, 0.26, 0.38); // Hunt: crimson
        else if (bi == 1) base = vec3(0.22, 0.88, 0.72); // Forage: teal
        else if (bi == 6) base = vec3(0.42, 0.66, 0.98); // Follow signal: blue
        else if (bi == 3) base = vec3(0.82, 0.44, 0.96); // Reproduce: violet
        else base = vec3(0.55, 0.62, 0.70);              // Wander/Rest
    } else if (u_vis_mode == 11) {
        base = mix(vec3(0.18, 0.84, 0.72), vec3(0.96, 0.28, 0.44), clamp(v_pref * 1.4, 0.0, 1.0));
    }

    vec3 trophic_rim = mix(vec3(0.20, 0.92, 0.80), vec3(0.98, 0.28, 0.44), clamp(v_pref * 1.5, 0.0, 1.0));
    vec3 core = base * (0.55 + 0.45 * v_energy);
    core = mix(core, vec3(0.92, 0.98, 1.0), nucleus * 0.45 * v_energy);

    float rim = smoothstep(0.03, -0.02, body) - smoothstep(-0.08, -0.14, body);
    vec3 col = core * membrane + trophic_rim * rim * (0.5 + 0.5 * v_health) + base * glow * 0.45;
    float alpha = clamp(membrane * 0.92 + glow * 0.55, 0.0, 1.0);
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
        if (r.extinct) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.55f, 0.58f, 0.62f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.32f, 0.92f, 0.82f, 1.0f));
        }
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
    SpawnPredator = 4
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

    GLFWwindow* window = glfwCreateWindow(1440, 860, "Eidolon — Artificial Life & Evolutionary Ecosystem Simulator", nullptr, nullptr);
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
    eid_camera_init(&cam, sim.world.config.width, sim.world.config.height, 1440.0f, 860.0f);
    GuiInputState input_st;
    input_st.cam = &cam;
    glfwSetWindowUserPointer(window, &input_st);
    glfwSetScrollCallback(window, scroll_callback);

    /* Shaders & GPU buffers */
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
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, pos_x)); glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, vel_x)); glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, radius)); glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, energy_norm)); glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5); glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, health)); glVertexAttribDivisor(5, 1);
    glEnableVertexAttribArray(6); glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, species_hue)); glVertexAttribDivisor(6, 1);
    glEnableVertexAttribArray(7); glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, food_pref)); glVertexAttribDivisor(7, 1);
    glEnableVertexAttribArray(8); glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, stride, (void*)offsetof(eid_organism_instance_t, behaviour)); glVertexAttribDivisor(8, 1);

    GLuint tex_nutr = create_field_texture(sim.world.config.grid_width, sim.world.config.grid_height);
    GLuint tex_tox  = create_field_texture(sim.world.config.grid_width, sim.world.config.grid_height);
    GLuint tex_pher = create_field_texture(sim.world.config.grid_width, sim.world.config.grid_height);
    GLuint tex_temp = create_field_texture(sim.world.config.grid_width, sim.world.config.grid_height);

    /* Live SQLite persistence (optional) */
    eid_sqlite_store_t* db_store = nullptr;
    bool db_recording = false;
    char db_file_buf[128] = "eidolon_live.db";
    if (sqlite_path && sqlite_path[0] != '\0') {
        std::snprintf(db_file_buf, sizeof(db_file_buf), "%s", sqlite_path);
        if (eid_sqlite_store_open(&db_store, db_file_buf, "gui_live") == EID_OK) {
            db_recording = true;
        }
    }

    /* UI State */
    int ticks_per_frame = 1;
    int worker_threads = (int)(sim.config.worker_threads > 0U ? sim.config.worker_threads : 1U);
    int vis_mode = (int)EID_VIS_NATURAL;
    float w_nutrient = 0.90f;
    float w_toxicity = 0.85f;
    float w_pheromone = 0.75f;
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
        int fb_w = 1440, fb_h = 860;
        glfwGetFramebufferSize(window, &fb_w, &fb_h);
        if (fb_w < 1) fb_w = 1;
        if (fb_h < 1) fb_h = 1;
        cam.viewport_w = (float)fb_w;
        cam.viewport_h = (float)fb_h;

        /* Mouse interaction on world canvas */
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
                    (void)eid_simulation_spawn_at(&sim, wp.x, wp.y, false);
                } else if (tool == WorldTool::SpawnPredator) {
                    (void)eid_simulation_spawn_at(&sim, wp.x, wp.y, true);
                }
            }
        }

        /* Step simulation */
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

        /* Smoothly follow selected organism */
        if (follow_selected && eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
            cam.center_x = sim.organisms.pos_x[selected.index];
            cam.center_y = sim.organisms.pos_y[selected.index];
        }

        /* Upload dynamic field textures */
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex_nutr);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)sim.world.config.grid_width, (GLsizei)sim.world.config.grid_height, GL_RED, GL_FLOAT, sim.world.nutrients);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, tex_tox);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)sim.world.config.grid_width, (GLsizei)sim.world.config.grid_height, GL_RED, GL_FLOAT, sim.world.toxicity);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, tex_pher);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)sim.world.config.grid_width, (GLsizei)sim.world.config.grid_height, GL_RED, GL_FLOAT, sim.world.pheromone);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, tex_temp);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)sim.world.config.grid_width, (GLsizei)sim.world.config.grid_height, GL_RED, GL_FLOAT, sim.world.temperature);

        /* Pack and upload GPU organism instances */
        uint32_t inst_count = eid_render_snapshot_build(&snap, &sim.organisms, sim.stats.tick, (eid_vis_mode_t)vis_mode);
        glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
        if (inst_count > 0U) {
            glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(inst_count * sizeof(eid_organism_instance_t)), snap.instances);
        }

        /* Render scene */
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.025f, 0.030f, 0.042f, 1.0f);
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

        /* Dear ImGui Research Workstation Overlay */
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        /* 1. Left Panel: Simulation, Tools, Layers & Persistence */
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(310, 620), ImGuiCond_FirstUseEver);
        ImGui::Begin("Eidolon Lab Controls");
        if (ImGui::Button(sim.paused ? "Resume" : "Pause", ImVec2(90, 0))) {
            sim.paused = !sim.paused;
        }
        ImGui::SameLine();
        if (ImGui::Button("Step", ImVec2(65, 0))) {
            bool was_paused = sim.paused;
            sim.paused = false;
            eid_simulation_step(&sim);
            sim.paused = was_paused;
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
        ImGui::RadioButton("Paint Food", &t_int, 1);
        ImGui::RadioButton("Drop Toxicity", &t_int, 2); ImGui::SameLine();
        ImGui::RadioButton("Herbivore", &t_int, 3);
        ImGui::RadioButton("Predator", &t_int, 4);
        tool = (WorldTool)t_int;
        ImGui::SliderFloat("Brush Radius", &brush_radius, 6.0f, 64.0f);

        ImGui::SeparatorText("Ecology Rules");
        ImGui::Checkbox("Predation", &sim.config.predation_enabled); ImGui::SameLine();
        ImGui::Checkbox("Pheromones", &sim.config.pheromones_enabled);
        ImGui::Checkbox("Mutation", &sim.config.mutation_enabled); ImGui::SameLine();
        ImGui::Checkbox("Recycling", &sim.config.recycling_enabled);

        ImGui::SeparatorText("Visualization & Field Layers");
        const char* vis_names[] = {
            "Natural", "Species", "Genetic Sim", "Energy", "Density", "Resources",
            "Chemicals", "Temperature", "Toxicity", "Behaviour", "Lineage", "Predator/Prey"
        };
        ImGui::Combo("Mode", &vis_mode, vis_names, 12);
        ImGui::SliderFloat("Nutrients", &w_nutrient, 0.0f, 1.0f);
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

        /* 2. Right Panel: Organism Inspector & Phylogenetic Species Tree */
        ImGui::SetNextWindowPos(ImVec2((float)fb_w - 332.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(320, 620), ImGuiCond_FirstUseEver);
        ImGui::Begin("Inspector & Phylogeny");
        if (ImGui::CollapsingHeader("Organism Inspector", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (eid_entity_pool_is_valid(&sim.organisms.pool, selected)) {
                uint32_t idx = selected.index;
                ImGui::Checkbox("Follow with Camera", &follow_selected);
                ImGui::Text("ID: %llu | Parent: %llu", (unsigned long long)sim.organisms.id[idx],
                            (unsigned long long)sim.organisms.parent_id[idx]);
                ImGui::Text("Species: #%u | Gen: %u | Offspring: %u",
                            sim.organisms.species_id[idx], sim.organisms.generation[idx],
                            sim.organisms.offspring_count[idx]);
                ImGui::Text("Behaviour: %s | Age: %.1fs",
                            behaviour_name(sim.organisms.behaviour[idx]), sim.organisms.age[idx]);
                float e_frac = sim.organisms.energy[idx] / std::max(sim.organisms.max_energy[idx], 1.0f);
                ImGui::ProgressBar(e_frac, ImVec2(-1, 0), "Energy");
                ImGui::ProgressBar(sim.organisms.health[idx], ImVec2(-1, 0), "Health");

                if (ImGui::TreeNode("Genome (18 Genes)")) {
                    for (int g = 0; g < EID_GENE_COUNT; ++g) {
                        const eid_gene_spec_t* sp = eid_gene_spec_get((eid_gene_id_t)g);
                        ImGui::Text("%-20s %.3f", sp->name, sim.organisms.genomes[idx].genes[g]);
                    }
                    ImGui::TreePop();
                }
            } else {
                ImGui::TextDisabled("Click an organism (Inspect mode) to view state & genome.");
            }
        }

        if (ImGui::CollapsingHeader("Phylogenetic Species Tree", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Show Extinct", &show_extinct_species);
            ImGui::Text("Active: %u | Total Observed: %u | H=%.3f",
                        sim.stats.active_species, sim.stats.total_species, sim.stats.species_entropy);
            ImGui::BeginChild("SpeciesTreeChild", ImVec2(0, 260), true);
            draw_species_node(&sim.species, 0U, show_extinct_species, 0);
            ImGui::EndChild();
        }
        ImGui::End();

        /* 3. Bottom Panel: Evolution & Ecology Dashboard */
        ImGui::SetNextWindowPos(ImVec2(12, (float)fb_h - 210.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2((float)fb_w - 24.0f, 198.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Evolution & Ecology Dashboard");
        ImGui::Text(
            "Tick: %llu | Pop: %u (Herb: %u, Pred: %u) | Births: %llu | Deaths: %llu (Pred: %llu, Tox: %llu) | Gen: %.2f | Var: %.4f | FPS: %.1f",
            (unsigned long long)sim.stats.tick,
            sim.stats.population, sim.stats.herbivore_count, sim.stats.predator_count,
            (unsigned long long)sim.stats.total_births, (unsigned long long)sim.stats.total_deaths,
            (unsigned long long)sim.stats.deaths_predation, (unsigned long long)sim.stats.deaths_toxicity,
            sim.stats.mean_generation, sim.stats.genetic_variance, ImGui::GetIO().Framerate
        );
        if (!hist_pop.empty()) {
            float w = (ImGui::GetContentRegionAvail().x - 24.0f) * 0.25f;
            ImGui::PlotLines("##pop", hist_pop.data(), (int)hist_pop.size(), 0, "Population", 0.0f, (float)sim.config.max_population, ImVec2(w, 120));
            ImGui::SameLine();
            ImGui::PlotLines("##pred", hist_pred.data(), (int)hist_pred.size(), 0, "Predators", 0.0f, (float)std::max<uint32_t>(sim.stats.population, 10U), ImVec2(w, 120));
            ImGui::SameLine();
            ImGui::PlotLines("##sp", hist_species.data(), (int)hist_species.size(), 0, "Active Species", 0.0f, 32.0f, ImVec2(w, 120));
            ImGui::SameLine();
            ImGui::PlotLines("##ent", hist_entropy.data(), (int)hist_entropy.size(), 0, "Shannon Entropy H", 0.0f, 3.5f, ImVec2(w, 120));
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
