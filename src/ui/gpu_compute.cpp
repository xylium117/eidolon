#include "eidolon/rendering/gpu_compute.h"

#ifdef EIDOLON_HAS_GUI

#include <glad/glad.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

const char* kFieldComputeSrc = R"GLSL(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(std430, binding = 0) readonly buffer FieldIn {
    float u_in[];
};

layout(std430, binding = 1) writeonly buffer FieldOut {
    float u_out[];
};

uniform ivec2 u_grid_size;
uniform float u_lambda;
uniform float u_decay_mul;
uniform float u_max_val;
uniform int u_toroidal;

int wrap_coord(int c, int lim) {
    if (u_toroidal != 0) {
        int r = c % lim;
        return (r < 0) ? (r + lim) : r;
    }
    return clamp(c, 0, lim - 1);
}

void main() {
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    if (x >= u_grid_size.x || y >= u_grid_size.y) return;

    int gw = u_grid_size.x;
    int gh = u_grid_size.y;

    int x_rt = wrap_coord(x + 1, gw);
    int x_lt = wrap_coord(x - 1, gw);
    int y_up = wrap_coord(y + 1, gh);
    int y_dn = wrap_coord(y - 1, gh);

    float center = u_in[y * gw + x];
    float lap = u_in[y * gw + x_rt] + u_in[y * gw + x_lt] +
                u_in[y_up * gw + x] + u_in[y_dn * gw + x] - 4.0 * center;

    float updated = (center + u_lambda * lap) * u_decay_mul;
    u_out[y * gw + x] = clamp(updated, 0.0, u_max_val);
}
)GLSL";

const char* kDensitySplatSrc = R"GLSL(
#version 450 core
layout(local_size_x = 256) in;

layout(std430, binding = 0) readonly buffer OrgPositions {
    vec2 u_pos[];
};

layout(std430, binding = 1) buffer DensityGrid {
    uint u_counts[];
};

uniform uint u_count;
uniform ivec2 u_grid_size;
uniform vec2 u_world_size;

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_count) return;

    vec2 p = u_pos[idx];
    vec2 uv = clamp(p / max(u_world_size, vec2(1e-4)), vec2(0.0), vec2(0.999999));
    int gx = clamp(int(uv.x * float(u_grid_size.x)), 0, u_grid_size.x - 1);
    int gy = clamp(int(uv.y * float(u_grid_size.y)), 0, u_grid_size.y - 1);
    atomicAdd(u_counts[gy * u_grid_size.x + gx], 1u);
}
)GLSL";

const char* kDensityToTexSrc = R"GLSL(
#version 450 core
layout(local_size_x = 16, local_size_y = 16) in;

layout(std430, binding = 1) readonly buffer DensityGrid {
    uint u_counts[];
};

layout(r32f, binding = 0) writeonly uniform image2D u_out_tex;

uniform ivec2 u_grid_size;
uniform float u_norm_scale;

void main() {
    int x = int(gl_GlobalInvocationID.x);
    int y = int(gl_GlobalInvocationID.y);
    if (x >= u_grid_size.x || y >= u_grid_size.y) return;

    uint c = u_counts[y * u_grid_size.x + x];
    float d = clamp(float(c) / max(u_norm_scale, 1.0), 0.0, 1.0);
    imageStore(u_out_tex, ivec2(x, y), vec4(d, 0.0, 0.0, 1.0));
}
)GLSL";

GLuint compile_compute_program(const char* src) {
    GLuint cs = glCreateShader(GL_COMPUTE_SHADER);
    glShaderSource(cs, 1, &src, nullptr);
    glCompileShader(cs);
    GLint ok = 0;
    glGetShaderiv(cs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(cs, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Compute shader compile error: %s\n", log);
        glDeleteShader(cs);
        return 0U;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, cs);
    glLinkProgram(prog);
    glDeleteShader(cs);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Compute program link error: %s\n", log);
        glDeleteProgram(prog);
        return 0U;
    }
    return prog;
}

} // namespace

struct eid_gpu_compute {
    uint32_t grid_w;
    uint32_t grid_h;
    uint32_t cell_count;
    uint32_t max_organisms;

    GLuint prog_field;
    GLuint prog_splat;
    GLuint prog_to_tex;

    GLuint ssbo_field_a;
    GLuint ssbo_field_b;
    GLuint ssbo_pos;
    GLuint ssbo_density;
    GLuint query_timer;

    GLint uf_grid_size;
    GLint uf_lambda;
    GLint uf_decay_mul;
    GLint uf_max_val;
    GLint uf_toroidal;

    GLint us_count;
    GLint us_grid_size;
    GLint us_world_size;

    GLint ut_grid_size;
    GLint ut_norm_scale;

    std::vector<float> pos_scratch;
};

extern "C" {

bool eid_gpu_compute_supported(void) {
    return glDispatchCompute != nullptr && glMemoryBarrier != nullptr &&
           glBindBufferBase != nullptr && glBindImageTexture != nullptr;
}

eid_gpu_compute_t* eid_gpu_compute_create(uint32_t grid_w, uint32_t grid_h,
                                          uint32_t max_organisms) {
    if (!eid_gpu_compute_supported() || grid_w == 0U || grid_h == 0U || max_organisms == 0U) {
        return nullptr;
    }
    auto* ctx = new eid_gpu_compute();
    ctx->grid_w = grid_w;
    ctx->grid_h = grid_h;
    ctx->cell_count = grid_w * grid_h;
    ctx->max_organisms = max_organisms;

    ctx->prog_field = compile_compute_program(kFieldComputeSrc);
    ctx->prog_splat = compile_compute_program(kDensitySplatSrc);
    ctx->prog_to_tex = compile_compute_program(kDensityToTexSrc);
    if (!ctx->prog_field || !ctx->prog_splat || !ctx->prog_to_tex) {
        eid_gpu_compute_destroy(ctx);
        return nullptr;
    }

    ctx->uf_grid_size = glGetUniformLocation(ctx->prog_field, "u_grid_size");
    ctx->uf_lambda = glGetUniformLocation(ctx->prog_field, "u_lambda");
    ctx->uf_decay_mul = glGetUniformLocation(ctx->prog_field, "u_decay_mul");
    ctx->uf_max_val = glGetUniformLocation(ctx->prog_field, "u_max_val");
    ctx->uf_toroidal = glGetUniformLocation(ctx->prog_field, "u_toroidal");

    ctx->us_count = glGetUniformLocation(ctx->prog_splat, "u_count");
    ctx->us_grid_size = glGetUniformLocation(ctx->prog_splat, "u_grid_size");
    ctx->us_world_size = glGetUniformLocation(ctx->prog_splat, "u_world_size");

    ctx->ut_grid_size = glGetUniformLocation(ctx->prog_to_tex, "u_grid_size");
    ctx->ut_norm_scale = glGetUniformLocation(ctx->prog_to_tex, "u_norm_scale");

    const GLsizeiptr field_bytes = static_cast<GLsizeiptr>(ctx->cell_count * sizeof(float));
    const GLsizeiptr pos_bytes = static_cast<GLsizeiptr>(max_organisms * 2U * sizeof(float));
    const GLsizeiptr dens_bytes = static_cast<GLsizeiptr>(ctx->cell_count * sizeof(uint32_t));

    glGenBuffers(1, &ctx->ssbo_field_a);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_field_a);
    glBufferData(GL_SHADER_STORAGE_BUFFER, field_bytes, nullptr, GL_DYNAMIC_COPY);

    glGenBuffers(1, &ctx->ssbo_field_b);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_field_b);
    glBufferData(GL_SHADER_STORAGE_BUFFER, field_bytes, nullptr, GL_DYNAMIC_COPY);

    glGenBuffers(1, &ctx->ssbo_pos);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_pos);
    glBufferData(GL_SHADER_STORAGE_BUFFER, pos_bytes, nullptr, GL_STREAM_DRAW);

    glGenBuffers(1, &ctx->ssbo_density);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_density);
    glBufferData(GL_SHADER_STORAGE_BUFFER, dens_bytes, nullptr, GL_DYNAMIC_COPY);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    glGenQueries(1, &ctx->query_timer);
    ctx->pos_scratch.resize(static_cast<size_t>(max_organisms) * 2U);
    return ctx;
}

void eid_gpu_compute_destroy(eid_gpu_compute_t* ctx) {
    if (!ctx)
        return;
    if (ctx->query_timer)
        glDeleteQueries(1, &ctx->query_timer);
    if (ctx->ssbo_field_a)
        glDeleteBuffers(1, &ctx->ssbo_field_a);
    if (ctx->ssbo_field_b)
        glDeleteBuffers(1, &ctx->ssbo_field_b);
    if (ctx->ssbo_pos)
        glDeleteBuffers(1, &ctx->ssbo_pos);
    if (ctx->ssbo_density)
        glDeleteBuffers(1, &ctx->ssbo_density);
    if (ctx->prog_field)
        glDeleteProgram(ctx->prog_field);
    if (ctx->prog_splat)
        glDeleteProgram(ctx->prog_splat);
    if (ctx->prog_to_tex)
        glDeleteProgram(ctx->prog_to_tex);
    delete ctx;
}

bool eid_gpu_compute_diffuse_field(eid_gpu_compute_t* ctx, float* host_field, float coeff,
                                   float decay, float max_val, float cell_w, float cell_h,
                                   bool toroidal, float dt) {
    if (!ctx || !host_field || dt <= 0.0f)
        return false;
    if (coeff <= 0.0f && decay <= 0.0f)
        return true;

    const float dx = (cell_w < cell_h) ? cell_w : cell_h;
    const float dx2 = dx * dx;
    const float raw_lambda = (coeff * dt) / dx2;

    uint32_t substeps = 1U;
    if (raw_lambda > 0.20f) {
        substeps = static_cast<uint32_t>(std::ceil(raw_lambda / 0.20f));
    }
    if (substeps > 64U)
        substeps = 64U;

    float lambda = raw_lambda / static_cast<float>(substeps);
    if (lambda > 0.249f)
        lambda = 0.249f;
    const float decay_mul =
        (decay > 0.0f) ? std::exp(-decay * (dt / static_cast<float>(substeps))) : 1.0f;

    const GLsizeiptr bytes = static_cast<GLsizeiptr>(ctx->cell_count * sizeof(float));
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_field_a);
    glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, bytes, host_field);

    glUseProgram(ctx->prog_field);
    glUniform2i(ctx->uf_grid_size, static_cast<GLint>(ctx->grid_w),
                static_cast<GLint>(ctx->grid_h));
    glUniform1f(ctx->uf_lambda, lambda);
    glUniform1f(ctx->uf_decay_mul, decay_mul);
    glUniform1f(ctx->uf_max_val, max_val);
    glUniform1i(ctx->uf_toroidal, toroidal ? 1 : 0);

    const GLuint gx = (ctx->grid_w + 15U) / 16U;
    const GLuint gy = (ctx->grid_h + 15U) / 16U;

    GLuint in_buf = ctx->ssbo_field_a;
    GLuint out_buf = ctx->ssbo_field_b;
    for (uint32_t s = 0U; s < substeps; ++s) {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, in_buf);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, out_buf);
        glDispatchCompute(gx, gy, 1U);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
        std::swap(in_buf, out_buf);
    }

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, in_buf);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, bytes, host_field);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    return true;
}

bool eid_gpu_compute_splat_density(eid_gpu_compute_t* ctx, const eid_organism_instance_t* instances,
                                   uint32_t count, float world_w, float world_h,
                                   uint32_t out_r32f_tex) {
    if (!ctx || out_r32f_tex == 0U)
        return false;
    if (count > ctx->max_organisms)
        count = ctx->max_organisms;

    for (uint32_t i = 0U; i < count; ++i) {
        ctx->pos_scratch[i * 2U + 0U] = instances[i].pos_x;
        ctx->pos_scratch[i * 2U + 1U] = instances[i].pos_y;
    }

    const GLuint zero = 0U;
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_density);
    glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);

    if (count > 0U) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->ssbo_pos);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                        static_cast<GLsizeiptr>(count * 2U * sizeof(float)),
                        ctx->pos_scratch.data());

        glUseProgram(ctx->prog_splat);
        glUniform1ui(ctx->us_count, count);
        glUniform2i(ctx->us_grid_size, static_cast<GLint>(ctx->grid_w),
                    static_cast<GLint>(ctx->grid_h));
        glUniform2f(ctx->us_world_size, world_w, world_h);

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ctx->ssbo_pos);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ctx->ssbo_density);
        glDispatchCompute((count + 255U) / 256U, 1U, 1U);
        glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }

    glUseProgram(ctx->prog_to_tex);
    glUniform2i(ctx->ut_grid_size, static_cast<GLint>(ctx->grid_w),
                static_cast<GLint>(ctx->grid_h));
    const float avg = (ctx->cell_count > 0U)
                          ? (static_cast<float>(count) / static_cast<float>(ctx->cell_count))
                          : 1.0f;
    glUniform1f(ctx->ut_norm_scale, std::max(avg * 4.0f, 4.0f));
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, ctx->ssbo_density);
    glBindImageTexture(0, out_r32f_tex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
    glDispatchCompute((ctx->grid_w + 15U) / 16U, (ctx->grid_h + 15U) / 16U, 1U);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    return true;
}

eid_gpu_compute_bench_t eid_gpu_compute_run_500k_bench(eid_gpu_compute_t* ctx) {
    eid_gpu_compute_bench_t res{};
    if (!ctx)
        return res;

    const uint32_t bw = 1024U;
    const uint32_t bh = 512U;
    const uint32_t b_cells = bw * bh; /* 524,288 field cells */
    const uint32_t b_orgs = 524288U;  /* 524,288 organisms */
    res.cells = b_cells;
    res.organisms = b_orgs;

    std::vector<float> field_data(b_cells, 12.5f);
    std::vector<float> org_pos(b_orgs * 2U);
    for (uint32_t i = 0U; i < b_orgs; ++i) {
        org_pos[i * 2U + 0U] = static_cast<float>((i * 73U) % 512U);
        org_pos[i * 2U + 1U] = static_cast<float>((i * 137U) % 512U);
    }

    GLuint b_fa = 0U, b_fb = 0U, b_pos = 0U, b_dens = 0U;
    glGenBuffers(1, &b_fa);
    glGenBuffers(1, &b_fb);
    glGenBuffers(1, &b_pos);
    glGenBuffers(1, &b_dens);

    glBindBuffer(GL_SHADER_STORAGE_BUFFER, b_fa);
    glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(b_cells * sizeof(float)),
                 field_data.data(), GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, b_fb);
    glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(b_cells * sizeof(float)),
                 nullptr, GL_DYNAMIC_COPY);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, b_pos);
    glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(b_orgs * 2U * sizeof(float)),
                 org_pos.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, b_dens);
    glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(b_cells * sizeof(uint32_t)),
                 nullptr, GL_DYNAMIC_COPY);

    const GLuint zero = 0U;
    glClearBufferData(GL_SHADER_STORAGE_BUFFER, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
    glFinish();

    /* 1. Time 524,288-cell 2D diffusion dispatch */
    glBeginQuery(GL_TIME_ELAPSED, ctx->query_timer);
    glUseProgram(ctx->prog_field);
    glUniform2i(ctx->uf_grid_size, static_cast<GLint>(bw), static_cast<GLint>(bh));
    glUniform1f(ctx->uf_lambda, 0.18f);
    glUniform1f(ctx->uf_decay_mul, 0.999f);
    glUniform1f(ctx->uf_max_val, 25.0f);
    glUniform1i(ctx->uf_toroidal, 1);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, b_fa);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, b_fb);
    glDispatchCompute(bw / 16U, bh / 16U, 1U);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    glEndQuery(GL_TIME_ELAPSED);
    GLuint64 ns_field = 0ULL;
    glGetQueryObjectui64v(ctx->query_timer, GL_QUERY_RESULT, &ns_field);

    /* 2. Time 524,288-organism atomic density splat */
    glBeginQuery(GL_TIME_ELAPSED, ctx->query_timer);
    glUseProgram(ctx->prog_splat);
    glUniform1ui(ctx->us_count, b_orgs);
    glUniform2i(ctx->us_grid_size, static_cast<GLint>(bw), static_cast<GLint>(bh));
    glUniform2f(ctx->us_world_size, 512.0f, 512.0f);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, b_pos);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, b_dens);
    glDispatchCompute(b_orgs / 256U, 1U, 1U);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    glEndQuery(GL_TIME_ELAPSED);
    GLuint64 ns_density = 0ULL;
    glGetQueryObjectui64v(ctx->query_timer, GL_QUERY_RESULT, &ns_density);

    glDeleteBuffers(1, &b_fa);
    glDeleteBuffers(1, &b_fb);
    glDeleteBuffers(1, &b_pos);
    glDeleteBuffers(1, &b_dens);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    res.ok = true;
    res.field_ms = static_cast<double>(ns_field) * 1e-6;
    res.density_ms = static_cast<double>(ns_density) * 1e-6;
    return res;
}

} // extern "C"

#else

extern "C" {

bool eid_gpu_compute_supported(void) { return false; }

eid_gpu_compute_t* eid_gpu_compute_create(uint32_t /*grid_w*/, uint32_t /*grid_h*/,
                                          uint32_t /*max_organisms*/
) {
    return nullptr;
}

void eid_gpu_compute_destroy(eid_gpu_compute_t* /*ctx*/) {}

bool eid_gpu_compute_diffuse_field(eid_gpu_compute_t* /*ctx*/, float* /*host_field*/,
                                   float /*coeff*/, float /*decay*/, float /*max_val*/,
                                   float /*cell_w*/, float /*cell_h*/, bool /*toroidal*/,
                                   float /*dt*/
) {
    return false;
}

bool eid_gpu_compute_splat_density(eid_gpu_compute_t* /*ctx*/,
                                   const eid_organism_instance_t* /*instances*/, uint32_t /*count*/,
                                   float /*world_w*/, float /*world_h*/, uint32_t /*out_r32f_tex*/
) {
    return false;
}

eid_gpu_compute_bench_t eid_gpu_compute_run_500k_bench(eid_gpu_compute_t* /*ctx*/) {
    eid_gpu_compute_bench_t res = {false, 0U, 0U, 0.0, 0.0};
    return res;
}

} // extern "C"

#endif
