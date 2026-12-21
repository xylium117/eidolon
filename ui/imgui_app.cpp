#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

extern "C" {
#include "eidolon/core/simulation.h"
#include "eidolon/ecology/disturbances.h"
#include "eidolon/persistence/checkpoint.h"
#include "eidolon/rendering/render_state.h"
}

static const char* FIELD_VERT_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_pos;\n"
    "out vec2 v_world;\n"
    "uniform vec2 u_cam_center;\n"
    "uniform vec2 u_view_half_world;\n"
    "void main() {\n"
    "    v_world = u_cam_center + a_pos * u_view_half_world;\n"
    "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";

static const char* FIELD_FRAG_SRC =
    "#version 330 core\n"
    "in vec2 v_world;\n"
    "out vec4 frag_col;\n"
    "uniform sampler2D u_nutrients;\n"
    "uniform vec2 u_world_size;\n"
    "void main() {\n"
    "    vec2 uv = v_world / u_world_size;\n"
    "    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {\n"
    "        frag_col = vec4(0.016, 0.020, 0.026, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    float n = clamp(texture(u_nutrients, uv).r, 0.0, 1.0);\n"
    "    vec3 c0 = vec3(0.030, 0.038, 0.050);\n"
    "    vec3 c1 = vec3(0.034, 0.165, 0.210);\n"
    "    vec3 c2 = vec3(0.095, 0.480, 0.465);\n"
    "    vec3 c3 = vec3(0.450, 0.880, 0.760);\n"
    "    vec3 col = (n < 0.33) ? mix(c0, c1, n / 0.33) :\n"
    "               (n < 0.66) ? mix(c1, c2, (n - 0.33) / 0.33) :\n"
    "                            mix(c2, c3, (n - 0.66) / 0.34);\n"
    "    vec2 g = abs(fract(uv * 16.0 - 0.5) - 0.5);\n"
    "    float line = 1.0 - smoothstep(0.0, 0.016, min(g.x, g.y));\n"
    "    col += vec3(0.05, 0.08, 0.10) * line;\n"
    "    frag_col = vec4(col, 1.0);\n"
    "}\n";

static const char* ORG_VERT_SRC =
    "#version 330 core\n"
    "layout(location = 0) in vec2 a_quad;\n"
    "layout(location = 1) in vec2 i_pos;\n"
    "layout(location = 2) in vec2 i_vel;\n"
    "layout(location = 3) in float i_radius;\n"
    "layout(location = 4) in float i_energy;\n"
    "layout(location = 5) in float i_health;\n"
    "layout(location = 6) in float i_hue;\n"
    "layout(location = 7) in float i_food_pref;\n"
    "uniform vec2 u_cam_center;\n"
    "uniform vec2 u_view_half_world;\n"
    "out vec2 v_uv;\n"
    "out float v_energy;\n"
    "out float v_health;\n"
    "out float v_hue;\n"
    "out float v_food_pref;\n"
    "void main() {\n"
    "    float sp = length(i_vel);\n"
    "    vec2 fwd = (sp > 1e-4) ? (i_vel / sp) : vec2(1.0, 0.0);\n"
    "    vec2 right = vec2(-fwd.y, fwd.x);\n"
    "    float stretch = 1.0 + clamp(sp * 0.012, 0.0, 0.45);\n"
    "    vec2 local = vec2(a_quad.x * stretch, a_quad.y) * i_radius * 1.65;\n"
    "    vec2 world = i_pos + fwd * local.x + right * local.y;\n"
    "    vec2 ndc = (world - u_cam_center) / u_view_half_world;\n"
    "    v_uv = a_quad;\n"
    "    v_energy = i_energy;\n"
    "    v_health = i_health;\n"
    "    v_hue = i_hue;\n"
    "    v_food_pref = i_food_pref;\n"
    "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
    "}\n";

static const char* ORG_FRAG_SRC =
    "#version 330 core\n"
    "in vec2 v_uv;\n"
    "in float v_energy;\n"
    "in float v_health;\n"
    "in float v_hue;\n"
    "in float v_food_pref;\n"
    "uniform int u_vis_mode;\n"
    "out vec4 frag_col;\n"
    "float smin(float a, float b, float k) {\n"
    "    float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1e-5), 0.0, 1.0);\n"
    "    return mix(b, a, h) - k * h * (1.0 - h);\n"
    "}\n"
    "vec3 palette(float t) {\n"
    "    return vec3(0.45, 0.52, 0.58) + vec3(0.38, 0.40, 0.36) *\n"
    "           cos(6.2831853 * (vec3(1.0) * t + vec3(0.48, 0.22, 0.05)));\n"
    "}\n"
    "void main() {\n"
    "    float head = length(v_uv - vec2(0.16, 0.0)) - 0.44;\n"
    "    float tail = length(v_uv + vec2(0.24, 0.0)) - 0.28;\n"
    "    float d = smin(head, tail, 0.22);\n"
    "    if (d > 0.25) discard;\n"
    "    float body = smoothstep(0.03, -0.05, d);\n"
    "    float glow = exp(-max(d, 0.0) * 11.0) * (0.28 + 0.55 * v_energy);\n"
    "    vec3 base = palette(v_hue);\n"
    "    if (u_vis_mode == 3) {\n"
    "        base = mix(vec3(0.18, 0.22, 0.32), vec3(0.22, 0.96, 0.84), v_energy);\n"
    "    } else if (u_vis_mode == 11) {\n"
    "        base = mix(vec3(0.18, 0.86, 0.72), vec3(0.95, 0.30, 0.46), v_food_pref);\n"
    "    }\n"
    "    vec3 rim = mix(vec3(0.20, 0.90, 0.80), vec3(0.95, 0.32, 0.48), v_food_pref);\n"
    "    float edge = smoothstep(0.03, -0.02, d) - smoothstep(-0.08, -0.16, d);\n"
    "    vec3 col = base * (0.55 + 0.45 * v_energy) * body + rim * edge * (0.4 + 0.6 * v_health) + base * glow * 0.42;\n"
    "    frag_col = vec4(col, clamp(body * 0.92 + glow * 0.55, 0.0, 1.0));\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader error:\n%s\n", log);
    }
    return sh;
}

static GLuint link_program(const char* vsrc, const char* fsrc) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vsrc);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fsrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

static void apply_eidolon_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 5.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 3.0f;
    style.WindowBorderSize = 1.0f;
    style.FramePadding = ImVec2(8.0f, 4.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.055f, 0.068f, 0.082f, 0.92f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.045f, 0.055f, 0.070f, 1.00f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.065f, 0.145f, 0.165f, 1.00f);
    c[ImGuiCol_Border]           = ImVec4(0.140f, 0.240f, 0.270f, 0.65f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.090f, 0.120f, 0.145f, 1.00f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.120f, 0.210f, 0.235f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.095f, 0.265f, 0.285f, 1.00f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.130f, 0.390f, 0.405f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.180f, 0.520f, 0.510f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.095f, 0.240f, 0.260f, 0.90f);
    c[ImGuiCol_PlotLines]        = ImVec4(0.240f, 0.900f, 0.800f, 1.00f);
    c[ImGuiCol_PlotHistogram]    = ImVec4(0.200f, 0.760f, 0.720f, 0.90f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.320f, 0.960f, 0.860f, 1.00f);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.240f, 0.840f, 0.780f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.420f, 0.980f, 0.900f, 1.00f);
}

struct AppState {
    eid_simulation_t sim{};
    eid_camera_t cam{};
    eid_render_snapshot_t snap{};
    eid_vis_mode_t vis_mode = EID_VIS_NATURAL;
    eid_handle_t selected = eid_handle_invalid();
    int ticks_per_frame = 1;
    bool panning = false;
    double last_mx = 0.0;
    double last_my = 0.0;
    char status_msg[128] = "Ready";

    static constexpr int HIST_LEN = 240;
    std::vector<float> hist_pop;
    std::vector<float> hist_nutr;
    std::vector<float> hist_gen;
    std::vector<float> hist_var;

    void push_history() {
        auto push = [](std::vector<float>& v, float val) {
            if (static_cast<int>(v.size()) >= HIST_LEN) {
                v.erase(v.begin());
            }
            v.push_back(val);
        };
        push(hist_pop, static_cast<float>(sim.stats.population));
        push(hist_nutr, static_cast<float>(sim.stats.total_world_nutrients));
        push(hist_gen, sim.stats.mean_generation);
        push(hist_var, sim.stats.genetic_variance);
    }

    void reset_history() {
        hist_pop.clear();
        hist_nutr.clear();
        hist_gen.clear();
        hist_var.clear();
        push_history();
    }
};

static void on_scroll(GLFWwindow* win, double, double yoff) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    auto* app = static_cast<AppState*>(glfwGetWindowUserPointer(win));
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    float factor = (yoff > 0.0) ? 1.15f : (1.0f / 1.15f);
    eid_camera_zoom_at(&app->cam, factor, static_cast<float>(mx), static_cast<float>(my));
}

static void on_mouse_button(GLFWwindow* win, int button, int action, int) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    auto* app = static_cast<AppState*>(glfwGetWindowUserPointer(win));
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    if (button == GLFW_MOUSE_BUTTON_RIGHT || button == GLFW_MOUSE_BUTTON_MIDDLE) {
        app->panning = (action == GLFW_PRESS);
        app->last_mx = mx;
        app->last_my = my;
    } else if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        eid_vec2_t wp = eid_camera_screen_to_world(&app->cam, static_cast<float>(mx), static_cast<float>(my));
        app->selected = eid_pick_organism(&app->sim.organisms, wp.x, wp.y, 14.0f);
    }
}

static void on_cursor_pos(GLFWwindow* win, double mx, double my) {
    auto* app = static_cast<AppState*>(glfwGetWindowUserPointer(win));
    if (app->panning) {
        float dx = static_cast<float>(mx - app->last_mx) / app->cam.zoom;
        float dy = static_cast<float>(my - app->last_my) / app->cam.zoom;
        eid_camera_pan(&app->cam, -dx, dy);
        app->last_mx = mx;
        app->last_my = my;
    }
}

int main() {
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW.\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* win = glfwCreateWindow(1440, 860, "Eidolon — Research Laboratory Workstation", nullptr, nullptr);
    if (!win) {
        std::fprintf(stderr, "Failed to create GLFW window.\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        std::fprintf(stderr, "Failed to initialize GLAD.\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }

    AppState app;
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.initial_population = 200U;
    cfg.max_population = 4096U;
    if (eid_simulation_init(&app.sim, &cfg) != EID_OK ||
        eid_render_snapshot_init(&app.snap, cfg.max_population) != EID_OK) {
        std::fprintf(stderr, "Failed to initialize Eidolon simulation.\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }
    eid_camera_init(&app.cam, cfg.world.width, cfg.world.height, 1440.0f, 860.0f);
    app.reset_history();

    glfwSetWindowUserPointer(win, &app);
    glfwSetScrollCallback(win, on_scroll);
    glfwSetMouseButtonCallback(win, on_mouse_button);
    glfwSetCursorPosCallback(win, on_cursor_pos);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    apply_eidolon_theme();
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    GLuint field_prog = link_program(FIELD_VERT_SRC, FIELD_FRAG_SRC);
    GLuint org_prog = link_program(ORG_VERT_SRC, ORG_FRAG_SRC);

    float quad_verts[12] = {
        -1.0f, -1.0f,  1.0f, -1.0f,  1.0f,  1.0f,
        -1.0f, -1.0f,  1.0f,  1.0f, -1.0f,  1.0f
    };

    GLuint field_vao = 0, quad_vbo = 0;
    glGenVertexArrays(1, &field_vao);
    glGenBuffers(1, &quad_vbo);
    glBindVertexArray(field_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad_verts), quad_verts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    GLuint org_vao = 0, inst_vbo = 0;
    glGenVertexArrays(1, &org_vao);
    glGenBuffers(1, &inst_vbo);
    glBindVertexArray(org_vao);
    glBindBuffer(GL_ARRAY_BUFFER, quad_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

    glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(cfg.max_population * sizeof(eid_organism_instance_t)),
        nullptr,
        GL_DYNAMIC_DRAW
    );
    auto stride = static_cast<GLsizei>(sizeof(eid_organism_instance_t));
    auto bind_attr = [&](GLuint loc, GLint size, size_t off) {
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, size, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<void*>(off));
        glVertexAttribDivisor(loc, 1);
    };
    bind_attr(1, 2, offsetof(eid_organism_instance_t, pos_x));
    bind_attr(2, 2, offsetof(eid_organism_instance_t, vel_x));
    bind_attr(3, 1, offsetof(eid_organism_instance_t, radius));
    bind_attr(4, 1, offsetof(eid_organism_instance_t, energy_norm));
    bind_attr(5, 1, offsetof(eid_organism_instance_t, health));
    bind_attr(6, 1, offsetof(eid_organism_instance_t, species_hue));
    bind_attr(7, 1, offsetof(eid_organism_instance_t, food_pref));

    uint32_t gw = app.sim.world.config.grid_width;
    uint32_t gh = app.sim.world.config.grid_height;
    std::vector<float> norm_field(static_cast<size_t>(gw) * static_cast<size_t>(gh));
    GLuint field_tex = 0;
    glGenTextures(1, &field_tex);
    glBindTexture(GL_TEXTURE_2D, field_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, static_cast<GLsizei>(gw), static_cast<GLsizei>(gh), 0, GL_RED, GL_FLOAT, nullptr);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    int frame_counter = 0;
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        if (!app.sim.paused) {
            for (int t = 0; t < app.ticks_per_frame; ++t) {
                eid_simulation_step(&app.sim);
            }
            if ((frame_counter++ % 4) == 0) {
                app.push_history();
            }
        }

        int fb_w = 1440, fb_h = 860;
        glfwGetFramebufferSize(win, &fb_w, &fb_h);
        if (fb_w < 1) fb_w = 1;
        if (fb_h < 1) fb_h = 1;
        app.cam.viewport_w = static_cast<float>(fb_w);
        app.cam.viewport_h = static_cast<float>(fb_h);
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.018f, 0.022f, 0.028f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        float inv_max = (app.sim.world.config.max_cell_nutrient > 1e-4f)
                            ? (1.0f / app.sim.world.config.max_cell_nutrient)
                            : 1.0f;
        for (uint32_t i = 0; i < app.sim.world.cell_count; ++i) {
            norm_field[i] = app.sim.world.nutrients[i] * inv_max;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, field_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(gw), static_cast<GLsizei>(gh), GL_RED, GL_FLOAT, norm_field.data());

        float half_w = 0.5f * app.cam.viewport_w / app.cam.zoom;
        float half_h = 0.5f * app.cam.viewport_h / app.cam.zoom;

        glUseProgram(field_prog);
        glUniform2f(glGetUniformLocation(field_prog, "u_cam_center"), app.cam.center_x, app.cam.center_y);
        glUniform2f(glGetUniformLocation(field_prog, "u_view_half_world"), half_w, half_h);
        glUniform2f(glGetUniformLocation(field_prog, "u_world_size"), app.sim.world.config.width, app.sim.world.config.height);
        glUniform1i(glGetUniformLocation(field_prog, "u_nutrients"), 0);
        glBindVertexArray(field_vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        uint32_t count = eid_render_snapshot_build(&app.snap, &app.sim.organisms, app.sim.stats.tick, app.vis_mode);
        if (count > 0U) {
            glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(count * sizeof(eid_organism_instance_t)), app.snap.instances);

            glUseProgram(org_prog);
            glUniform2f(glGetUniformLocation(org_prog, "u_cam_center"), app.cam.center_x, app.cam.center_y);
            glUniform2f(glGetUniformLocation(org_prog, "u_view_half_world"), half_w, half_h);
            glUniform1i(glGetUniformLocation(org_prog, "u_vis_mode"), static_cast<int>(app.vis_mode));
            glBindVertexArray(org_vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, static_cast<GLsizei>(count));
        }

        // ---- Dear ImGui Research Workstation Overlay ----
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Left: Controls
        ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(270, 480), ImGuiCond_FirstUseEver);
        ImGui::Begin("Simulation Controls");
        if (ImGui::Button(app.sim.paused ? "Resume" : "Pause", ImVec2(80, 0))) {
            app.sim.paused = !app.sim.paused;
        }
        ImGui::SameLine();
        if (ImGui::Button("Step", ImVec2(60, 0))) {
            bool was = app.sim.paused;
            app.sim.paused = false;
            eid_simulation_step(&app.sim);
            app.sim.paused = was;
            app.push_history();
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset", ImVec2(64, 0))) {
            eid_simulation_reset(&app.sim);
            app.selected = eid_handle_invalid();
            app.reset_history();
            std::snprintf(app.status_msg, sizeof(app.status_msg), "Simulation reset");
        }

        ImGui::SliderInt("Ticks / Frame", &app.ticks_per_frame, 1, 16);
        ImGui::Separator();

        ImGui::Text("Visualization Mode");
        int mode_idx = (app.vis_mode == EID_VIS_ENERGY) ? 1 : (app.vis_mode == EID_VIS_PREDATOR_PREY) ? 2 : 0;
        const char* modes[] = {"Natural Species", "Energy Distribution", "Predator-Prey Trophic"};
        if (ImGui::Combo("##vismode", &mode_idx, modes, 3)) {
            app.vis_mode = (mode_idx == 1) ? EID_VIS_ENERGY : (mode_idx == 2) ? EID_VIS_PREDATOR_PREY : EID_VIS_NATURAL;
        }

        ImGui::Separator();
        ImGui::Text("Evolutionary Rules");
        ImGui::Checkbox("Genetic Mutation", &app.sim.config.mutation_enabled);
        ImGui::Checkbox("Nutrient Recycling", &app.sim.config.recycling_enabled);

        ImGui::Separator();
        ImGui::Text("Environmental Disturbances");
        if (ImGui::Button("Resource Collapse (-50%)", ImVec2(-1, 0))) {
            eid_disturbance_apply(&app.sim, EID_DISTURB_RESOURCE_COLLAPSE, 0.5f);
            std::snprintf(app.status_msg, sizeof(app.status_msg), "Applied -50%% resource collapse");
        }
        if (ImGui::Button("Nutrient Influx (+35%)", ImVec2(-1, 0))) {
            eid_disturbance_apply(&app.sim, EID_DISTURB_NUTRIENT_INFLUX, 0.35f);
            std::snprintf(app.status_msg, sizeof(app.status_msg), "Applied +35%% nutrient influx");
        }
        if (ImGui::Button("Temperature Shift (+5 C)", ImVec2(-1, 0))) {
            eid_disturbance_apply(&app.sim, EID_DISTURB_TEMP_SHIFT, 5.0f);
            std::snprintf(app.status_msg, sizeof(app.status_msg), "Shifted temperature +5 C");
        }

        ImGui::Separator();
        ImGui::Text("Persistence");
        if (ImGui::Button("Save Checkpoint", ImVec2(-1, 0))) {
            eid_status_t st = eid_checkpoint_save(&app.sim, "eidolon_gui.eid");
            std::snprintf(app.status_msg, sizeof(app.status_msg), "Checkpoint: %s", eid_status_str(st));
        }
        if (ImGui::Button("Export SQL Snapshot", ImVec2(-1, 0))) {
            eid_status_t st = eid_export_sql_snapshot(&app.sim, "gui_session", "eidolon_gui.sql");
            std::snprintf(app.status_msg, sizeof(app.status_msg), "SQL Export: %s", eid_status_str(st));
        }

        ImGui::Separator();
        ImGui::Text("Telemetry");
        ImGui::Text("Tick:      %llu", static_cast<unsigned long long>(app.sim.stats.tick));
        ImGui::Text("Pop:       %u / %u", app.sim.stats.population, app.sim.config.max_population);
        ImGui::Text("Births:    %llu", static_cast<unsigned long long>(app.sim.stats.total_births));
        ImGui::Text("Deaths:    %llu", static_cast<unsigned long long>(app.sim.stats.total_deaths));
        ImGui::Text("Nutrients: %.1f", app.sim.stats.total_world_nutrients);
        ImGui::Text("Mean Gen:  %.2f", app.sim.stats.mean_generation);
        ImGui::Text("Variance:  %.5f", app.sim.stats.genetic_variance);
        ImGui::Text("FPS:       %.1f", ImGui::GetIO().Framerate);
        ImGui::TextDisabled("%s", app.status_msg);
        ImGui::End();

        // Right: Organism Inspector
        ImGui::SetNextWindowPos(ImVec2(static_cast<float>(fb_w) - 312.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(300, 480), ImGuiCond_FirstUseEver);
        ImGui::Begin("Organism Inspector");
        if (eid_entity_pool_is_valid(&app.sim.organisms.pool, app.selected)) {
            uint32_t i = app.selected.index;
            const auto& o = app.sim.organisms;
            ImGui::Text("ID: #%llu  (Parent: #%llu)", static_cast<unsigned long long>(o.id[i]), static_cast<unsigned long long>(o.parent_id[i]));
            ImGui::Text("Species: %u   Gen: %u", o.species_id[i], o.generation[i]);
            ImGui::Text("Age: %.1f / %.1f", o.age[i], o.genomes[i].genes[EID_GENE_LIFESPAN]);
            float e_frac = (o.max_energy[i] > 1e-4f) ? (o.energy[i] / o.max_energy[i]) : 0.0f;
            ImGui::ProgressBar(e_frac, ImVec2(-1, 0), "Energy");
            ImGui::Text("Energy: %.1f / %.1f", o.energy[i], o.max_energy[i]);
            ImGui::Text("Size: %.2f  Mass: %.2f  Offspring: %u", o.body_size[i], o.mass[i], o.offspring_count[i]);
            ImGui::Text("Pos: (%.1f, %.1f)", o.pos_x[i], o.pos_y[i]);
            ImGui::Separator();
            ImGui::Text("Genome (18 normalized genes)");
            float norm_genes[EID_GENE_COUNT];
            for (int g = 0; g < EID_GENE_COUNT; ++g) {
                norm_genes[g] = eid_genome_normalize_gene(static_cast<eid_gene_id_t>(g), o.genomes[i].genes[g]);
            }
            ImGui::PlotHistogram("##genes", norm_genes, EID_GENE_COUNT, 0, nullptr, 0.0f, 1.0f, ImVec2(-1, 110));
            for (int g = 0; g < EID_GENE_COUNT; ++g) {
                const eid_gene_spec_t* spec = eid_gene_spec_get(static_cast<eid_gene_id_t>(g));
                ImGui::Text("%-20s %.3f", spec->name, o.genomes[i].genes[g]);
            }
        } else {
            ImGui::TextDisabled("Left-click any organism in the world\nto inspect its genome & lineage.");
            ImGui::Spacing();
            ImGui::TextDisabled("Right-drag: Pan camera");
            ImGui::TextDisabled("Scroll: Zoom at cursor");
        }
        ImGui::End();

        // Bottom: Evolution Analytics Charts
        ImGui::SetNextWindowPos(ImVec2(12.0f, static_cast<float>(fb_h) - 182.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(fb_w) - 24.0f, 170.0f), ImGuiCond_FirstUseEver);
        ImGui::Begin("Evolution Analytics");
        if (!app.hist_pop.empty()) {
            float w = (ImGui::GetContentRegionAvail().x - 24.0f) * 0.25f;
            ImGui::PlotLines("Population", app.hist_pop.data(), static_cast<int>(app.hist_pop.size()), 0, nullptr, 0.0f, static_cast<float>(app.sim.config.max_population), ImVec2(w, 100));
            ImGui::SameLine();
            ImGui::PlotLines("Nutrients", app.hist_nutr.data(), static_cast<int>(app.hist_nutr.size()), 0, nullptr, 0.0f, FLT_MAX, ImVec2(w, 100));
            ImGui::SameLine();
            ImGui::PlotLines("Mean Gen", app.hist_gen.data(), static_cast<int>(app.hist_gen.size()), 0, nullptr, 0.0f, FLT_MAX, ImVec2(w, 100));
            ImGui::SameLine();
            ImGui::PlotLines("Variance", app.hist_var.data(), static_cast<int>(app.hist_var.size()), 0, nullptr, 0.0f, FLT_MAX, ImVec2(w, 100));
        }
        ImGui::End();

        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(win);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glDeleteTextures(1, &field_tex);
    glDeleteBuffers(1, &inst_vbo);
    glDeleteBuffers(1, &quad_vbo);
    glDeleteVertexArrays(1, &org_vao);
    glDeleteVertexArrays(1, &field_vao);
    glDeleteProgram(org_prog);
    glDeleteProgram(field_prog);
    eid_render_snapshot_destroy(&app.snap);
    eid_simulation_destroy(&app.sim);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
