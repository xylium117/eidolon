// Signed distance field primitives for procedural organism bodies.
#ifndef EIDOLON_SDF_GLSL
#define EIDOLON_SDF_GLSL

float eid_sd_circle(vec2 p, float r) {
    return length(p) - r;
}

float eid_sd_capsule(vec2 p, vec2 a, vec2 b, float r) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h) - r;
}

float eid_smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / max(k, 1e-5), 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

#endif
