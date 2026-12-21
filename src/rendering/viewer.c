#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLFW/glfw3.h>
#include <glad/glad.h>

#include "eidolon/core/simulation.h"
#include "eidolon/rendering/render_state.h"

static const char* FIELD_VERT_SRC = "#version 330 core\n"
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
    "        frag_col = vec4(0.018, 0.022, 0.028, 1.0);\n"
    "        return;\n"
    "    }\n"
    "    float n = clamp(texture(u_nutrients, uv).r, 0.0, 1.0);\n"
    "    vec3 c0 = vec3(0.032, 0.040, 0.052);\n"
    "    vec3 c1 = vec3(0.035, 0.165, 0.210);\n"
    "    vec3 c2 = vec3(0.095, 0.480, 0.470);\n"
    "    vec3 c3 = vec3(0.450, 0.880, 0.760);\n"
    "    vec3 col = (n < 0.33) ? mix(c0, c1, n / 0.33) :\n"
    "               (n < 0.66) ? mix(c1, c2, (n - 0.33) / 0.33) :\n"
    "                            mix(c2, c3, (n - 0.66) / 0.34);\n"
    "    vec2 g = abs(fract(uv * 16.0 - 0.5) - 0.5);\n"
    "    float line = 1.0 - smoothstep(0.0, 0.018, min(g.x, g.y));\n"
    "    col += vec3(0.06, 0.09, 0.11) * line;\n"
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
    "    vec2 local = vec2(a_quad.x * stretch, a_quad.y) * i_radius * 1.6;\n"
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
    "    vec3 col = base * (0.55 + 0.45 * v_energy) * body + rim * edge * (0.4 + 0.6 * v_health) + "
    "base * glow * 0.4;\n"
    "    frag_col = vec4(col, clamp(body * 0.92 + glow * 0.55, 0.0, 1.0));\n"
    "}\n";

typedef struct viewer_state {
    eid_simulation_t sim;
    eid_camera_t cam;
    eid_render_snapshot_t snap;
    eid_vis_mode_t vis_mode;
    int ticks_per_frame;
    bool panning;
    double last_mx;
    double last_my;
} viewer_state_t;

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof(log), NULL, log);
        fprintf(stderr, "Shader compile error:\n%s\n", log);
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

static void on_scroll(GLFWwindow* win, double xoff, double yoff) {
    (void)xoff;
    viewer_state_t* st = (viewer_state_t*)glfwGetWindowUserPointer(win);
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    float factor = (yoff > 0.0) ? 1.15f : (1.0f / 1.15f);
    eid_camera_zoom_at(&st->cam, factor, (float)mx, (float)my);
}

static void on_mouse_button(GLFWwindow* win, int button, int action, int mods) {
    (void)mods;
    viewer_state_t* st = (viewer_state_t*)glfwGetWindowUserPointer(win);
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(win, &mx, &my);
    if (button == GLFW_MOUSE_BUTTON_RIGHT || button == GLFW_MOUSE_BUTTON_MIDDLE) {
        st->panning = (action == GLFW_PRESS);
        st->last_mx = mx;
        st->last_my = my;
    } else if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        eid_vec2_t wp = eid_camera_screen_to_world(&st->cam, (float)mx, (float)my);
        eid_handle_t h = eid_pick_organism(&st->sim.organisms, wp.x, wp.y, 12.0f);
        if (eid_entity_pool_is_valid(&st->sim.organisms.pool, h)) {
            uint32_t idx = h.index;
            printf("Picked org #%llu | gen=%u age=%.1f energy=%.1f size=%.2f speed=%.1f "
                   "food_pref=%.2f offspring=%u\n",
                   (unsigned long long)st->sim.organisms.id[idx], st->sim.organisms.generation[idx],
                   st->sim.organisms.age[idx], st->sim.organisms.energy[idx],
                   st->sim.organisms.body_size[idx],
                   st->sim.organisms.genomes[idx].genes[EID_GENE_MAX_SPEED],
                   st->sim.organisms.genomes[idx].genes[EID_GENE_FOOD_PREFERENCE],
                   st->sim.organisms.offspring_count[idx]);
        }
    }
}

static void on_cursor_pos(GLFWwindow* win, double mx, double my) {
    viewer_state_t* st = (viewer_state_t*)glfwGetWindowUserPointer(win);
    if (st->panning) {
        float dx = (float)(mx - st->last_mx) / st->cam.zoom;
        float dy = (float)(my - st->last_my) / st->cam.zoom;
        eid_camera_pan(&st->cam, -dx, dy);
        st->last_mx = mx;
        st->last_my = my;
    }
}

static void on_key(GLFWwindow* win, int key, int scancode, int action, int mods) {
    (void)scancode;
    (void)mods;
    if (action != GLFW_PRESS)
        return;
    viewer_state_t* st = (viewer_state_t*)glfwGetWindowUserPointer(win);
    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(win, GLFW_TRUE);
    } else if (key == GLFW_KEY_SPACE) {
        st->sim.paused = !st->sim.paused;
    } else if (key == GLFW_KEY_S) {
        bool was = st->sim.paused;
        st->sim.paused = false;
        eid_simulation_step(&st->sim);
        st->sim.paused = was;
    } else if (key == GLFW_KEY_R) {
        eid_simulation_reset(&st->sim);
    } else if (key == GLFW_KEY_1) {
        st->vis_mode = EID_VIS_NATURAL;
    } else if (key == GLFW_KEY_2) {
        st->vis_mode = EID_VIS_ENERGY;
    } else if (key == GLFW_KEY_3) {
        st->vis_mode = EID_VIS_PREDATOR_PREY;
    } else if (key == GLFW_KEY_UP) {
        if (st->ticks_per_frame < 16)
            st->ticks_per_frame *= 2;
    } else if (key == GLFW_KEY_DOWN) {
        if (st->ticks_per_frame > 1)
            st->ticks_per_frame /= 2;
    }
}

int main(void) {
    if (!glfwInit()) {
        fprintf(stderr, "Failed to initialize GLFW.\n");
        return 1;
    }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* win = glfwCreateWindow(1280, 720, "Eidolon — Live Ecosystem Viewer", NULL, NULL);
    if (!win) {
        fprintf(stderr, "Failed to create GLFW window.\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        fprintf(stderr, "Failed to initialize GLAD.\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }

    viewer_state_t st;
    memset(&st, 0, sizeof(st));
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.initial_population = 180U;
    cfg.max_population = 4096U;
    if (eid_simulation_init(&st.sim, &cfg) != EID_OK ||
        eid_render_snapshot_init(&st.snap, cfg.max_population) != EID_OK) {
        fprintf(stderr, "Failed to initialize Eidolon simulation.\n");
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }
    eid_camera_init(&st.cam, cfg.world.width, cfg.world.height, 1280.0f, 720.0f);
    st.vis_mode = EID_VIS_NATURAL;
    st.ticks_per_frame = 1;

    glfwSetWindowUserPointer(win, &st);
    glfwSetScrollCallback(win, on_scroll);
    glfwSetMouseButtonCallback(win, on_mouse_button);
    glfwSetCursorPosCallback(win, on_cursor_pos);
    glfwSetKeyCallback(win, on_key);

    GLuint field_prog = link_program(FIELD_VERT_SRC, FIELD_FRAG_SRC);
    GLuint org_prog = link_program(ORG_VERT_SRC, ORG_FRAG_SRC);

    float quad_verts[12] = {-1.0f, -1.0f, 1.0f, -1.0f, 1.0f,  1.0f,
                            -1.0f, -1.0f, 1.0f, 1.0f,  -1.0f, 1.0f};

    GLuint field_vao = 0, quad_vbo = 0;
    glGenVertexArrays(1, &field_vao);
    glGenBuffers(1, &quad_vbo);
    glBindVertexArray(field_vao);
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
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(cfg.max_population * sizeof(eid_organism_instance_t)), NULL,
                 GL_DYNAMIC_DRAW);
    size_t stride = sizeof(eid_organism_instance_t);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, pos_x));
    glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, vel_x));
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, radius));
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, energy_norm));
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, health));
    glVertexAttribDivisor(5, 1);
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, species_hue));
    glVertexAttribDivisor(6, 1);
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, (GLsizei)stride,
                          (void*)offsetof(eid_organism_instance_t, food_pref));
    glVertexAttribDivisor(7, 1);

    uint32_t gw = st.sim.world.config.grid_width;
    uint32_t gh = st.sim.world.config.grid_height;
    float* norm_field = (float*)malloc((size_t)gw * (size_t)gh * sizeof(float));
    GLuint field_tex = 0;
    glGenTextures(1, &field_tex);
    glBindTexture(GL_TEXTURE_2D, field_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, (GLsizei)gw, (GLsizei)gh, 0, GL_RED, GL_FLOAT, NULL);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    printf("Eidolon Viewer controls: [Space] Pause  [S] Step  [R] Reset  [1/2/3] Vis Mode  "
           "[Up/Down] Speed  [Scroll] Zoom  [RightDrag] Pan  [LeftClick] Inspect\n");

    char title[192];
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        if (!st.sim.paused) {
            for (int t = 0; t < st.ticks_per_frame; ++t) {
                eid_simulation_step(&st.sim);
            }
        }

        int fb_w = 1280, fb_h = 720;
        glfwGetFramebufferSize(win, &fb_w, &fb_h);
        if (fb_w < 1)
            fb_w = 1;
        if (fb_h < 1)
            fb_h = 1;
        st.cam.viewport_w = (float)fb_w;
        st.cam.viewport_h = (float)fb_h;
        glViewport(0, 0, fb_w, fb_h);
        glClearColor(0.02f, 0.024f, 0.03f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        float inv_max = (st.sim.world.config.max_cell_nutrient > 1e-4f)
                            ? (1.0f / st.sim.world.config.max_cell_nutrient)
                            : 1.0f;
        for (uint32_t i = 0; i < st.sim.world.cell_count; ++i) {
            norm_field[i] = st.sim.world.nutrients[i] * inv_max;
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, field_tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)gw, (GLsizei)gh, GL_RED, GL_FLOAT,
                        norm_field);

        float half_w = 0.5f * st.cam.viewport_w / st.cam.zoom;
        float half_h = 0.5f * st.cam.viewport_h / st.cam.zoom;

        glUseProgram(field_prog);
        glUniform2f(glGetUniformLocation(field_prog, "u_cam_center"), st.cam.center_x,
                    st.cam.center_y);
        glUniform2f(glGetUniformLocation(field_prog, "u_view_half_world"), half_w, half_h);
        glUniform2f(glGetUniformLocation(field_prog, "u_world_size"), st.sim.world.config.width,
                    st.sim.world.config.height);
        glUniform1i(glGetUniformLocation(field_prog, "u_nutrients"), 0);
        glBindVertexArray(field_vao);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        uint32_t count =
            eid_render_snapshot_build(&st.snap, &st.sim.organisms, st.sim.stats.tick, st.vis_mode);
        if (count > 0U) {
            glBindBuffer(GL_ARRAY_BUFFER, inst_vbo);
            glBufferSubData(GL_ARRAY_BUFFER, 0,
                            (GLsizeiptr)(count * sizeof(eid_organism_instance_t)),
                            st.snap.instances);

            glUseProgram(org_prog);
            glUniform2f(glGetUniformLocation(org_prog, "u_cam_center"), st.cam.center_x,
                        st.cam.center_y);
            glUniform2f(glGetUniformLocation(org_prog, "u_view_half_world"), half_w, half_h);
            glUniform1i(glGetUniformLocation(org_prog, "u_vis_mode"), (int)st.vis_mode);
            glBindVertexArray(org_vao);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)count);
        }

        snprintf(title, sizeof(title),
                 "Eidolon | tick=%llu  pop=%u  gen=%.2f  nutr=%.0f  speed=%dx  %s",
                 (unsigned long long)st.sim.stats.tick, st.sim.stats.population,
                 st.sim.stats.mean_generation, st.sim.stats.total_world_nutrients,
                 st.ticks_per_frame, st.sim.paused ? "[PAUSED]" : "");
        glfwSetWindowTitle(win, title);
        glfwSwapBuffers(win);
    }

    free(norm_field);
    glDeleteTextures(1, &field_tex);
    glDeleteBuffers(1, &inst_vbo);
    glDeleteBuffers(1, &quad_vbo);
    glDeleteVertexArrays(1, &org_vao);
    glDeleteVertexArrays(1, &field_vao);
    glDeleteProgram(org_prog);
    glDeleteProgram(field_prog);
    eid_render_snapshot_destroy(&st.snap);
    eid_simulation_destroy(&st.sim);
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
