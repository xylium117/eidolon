#include "eidolon/behaviour/neural_network.h"

#include <math.h>

static float clamp_w(float v, float lim) {
    if (v < -lim) return -lim;
    if (v > lim) return lim;
    return v;
}

void eid_nn_init_random(eid_neural_net_t* nn, eid_rng_t* rng, float scale) {
    if (!nn || !rng) return;
    if (scale <= 0.0f) scale = 0.5f;
    for (int i = 0; i < EID_NN_INPUTS * EID_NN_HIDDEN; ++i) {
        nn->w_ih[i] = eid_rng_gaussian(rng, 0.0f, scale);
    }
    for (int i = 0; i < EID_NN_HIDDEN; ++i) {
        nn->b_h[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.25f);
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_OUTPUTS; ++i) {
        nn->w_ho[i] = eid_rng_gaussian(rng, 0.0f, scale);
    }
    for (int i = 0; i < EID_NN_OUTPUTS; ++i) {
        nn->b_o[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.25f);
    }
}

void eid_nn_mutate(eid_neural_net_t* nn, float prob, float strength, eid_rng_t* rng) {
    if (!nn || !rng || prob <= 0.0f || strength <= 0.0f) return;
    const float max_w = 4.0f;
    for (int i = 0; i < EID_NN_INPUTS * EID_NN_HIDDEN; ++i) {
        if (eid_rng_float01(rng) < prob) {
            nn->w_ih[i] = clamp_w(nn->w_ih[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
    for (int i = 0; i < EID_NN_HIDDEN; ++i) {
        if (eid_rng_float01(rng) < prob) {
            nn->b_h[i] = clamp_w(nn->b_h[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_OUTPUTS; ++i) {
        if (eid_rng_float01(rng) < prob) {
            nn->w_ho[i] = clamp_w(nn->w_ho[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
    for (int i = 0; i < EID_NN_OUTPUTS; ++i) {
        if (eid_rng_float01(rng) < prob) {
            nn->b_o[i] = clamp_w(nn->b_o[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
}

void eid_nn_forward(
    const eid_neural_net_t* nn,
    const float inputs[EID_NN_INPUTS],
    float outputs[EID_NN_OUTPUTS]
) {
    float hidden[EID_NN_HIDDEN];
    for (int h = 0; h < EID_NN_HIDDEN; ++h) {
        float acc = nn->b_h[h];
        for (int i = 0; i < EID_NN_INPUTS; ++i) {
            acc += nn->w_ih[i * EID_NN_HIDDEN + h] * inputs[i];
        }
        hidden[h] = tanhf(acc);
    }
    for (int o = 0; o < EID_NN_OUTPUTS; ++o) {
        float acc = nn->b_o[o];
        for (int h = 0; h < EID_NN_HIDDEN; ++h) {
            acc += nn->w_ho[h * EID_NN_OUTPUTS + o] * hidden[h];
        }
        outputs[o] = tanhf(acc);
    }
}
