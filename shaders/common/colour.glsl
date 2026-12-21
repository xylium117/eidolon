// Scientific palette helpers (restained dark charcoal + bioluminescent cyan/teal/violet).
#ifndef EIDOLON_COLOUR_GLSL
#define EIDOLON_COLOUR_GLSL

vec3 eid_species_colour(float hue_norm) {
    // Cosine palette tuned for high legibility on dark charcoal backgrounds.
    vec3 a = vec3(0.45, 0.52, 0.58);
    vec3 b = vec3(0.38, 0.40, 0.36);
    vec3 c = vec3(1.0, 1.0, 1.0);
    vec3 d = vec3(0.48, 0.22, 0.05);
    return a + b * cos(6.2831853 * (c * hue_norm + d));
}

vec3 eid_nutrient_heatmap(float v) {
    v = clamp(v, 0.0, 1.0);
    vec3 c0 = vec3(0.035, 0.045, 0.060); // Deep charcoal
    vec3 c1 = vec3(0.040, 0.200, 0.240); // Dark teal
    vec3 c2 = vec3(0.110, 0.560, 0.540); // Bioluminescent teal
    vec3 c3 = vec3(0.520, 0.920, 0.800); // Bright cyan-mint
    if (v < 0.33) return mix(c0, c1, v / 0.33);
    if (v < 0.66) return mix(c1, c2, (v - 0.33) / 0.33);
    return mix(c2, c3, (v - 0.66) / 0.34);
}

vec3 eid_toxicity_heatmap(float v) {
    v = clamp(v, 0.0, 1.0);
    vec3 c0 = vec3(0.0, 0.0, 0.0);
    vec3 c1 = vec3(0.28, 0.08, 0.36);
    vec3 c2 = vec3(0.76, 0.24, 0.44);
    return mix(mix(c0, c1, clamp(v * 2.0, 0.0, 1.0)), c2, clamp(v * 2.0 - 1.0, 0.0, 1.0));
}

#endif
