// Common GLSL procedural noise helpers for Eidolon shaders.
#ifndef EIDOLON_NOISE_GLSL
#define EIDOLON_NOISE_GLSL

float eid_hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float eid_value_noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);

    float a = eid_hash21(i);
    float b = eid_hash21(i + vec2(1.0, 0.0));
    float c = eid_hash21(i + vec2(0.0, 1.0));
    float d = eid_hash21(i + vec2(1.0, 1.0));

    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float eid_fbm(vec2 p) {
    float value = 0.0;
    float amp = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        value += amp * eid_value_noise(p);
        p = rot * p * 2.02;
        amp *= 0.5;
    }
    return value;
}

#endif
