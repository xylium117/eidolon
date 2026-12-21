#include "eidolon/behaviour/neural_network.h"

#include <math.h>
#include <string.h>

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
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_HIDDEN; ++i) {
        nn->w_hh[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.35f);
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
    float* arr = &nn->w_ih[0];
    size_t count = sizeof(eid_neural_net_t) / sizeof(float);
    for (size_t i = 0; i < count; ++i) {
        if (eid_rng_float01(rng) < prob) {
            arr[i] = clamp_w(arr[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
}

void eid_nn_crossover(
    const eid_neural_net_t* a,
    const eid_neural_net_t* b,
    eid_neural_net_t* out,
    eid_rng_t* rng
) {
    if (!a || !b || !out) return;
    const float* fa = &a->w_ih[0];
    const float* fb = &b->w_ih[0];
    float* fo = &out->w_ih[0];
    size_t count = sizeof(eid_neural_net_t) / sizeof(float);
    for (size_t i = 0; i < count; ++i) {
        bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1U) == 0U);
        fo[i] = take_a ? fa[i] : fb[i];
    }
}

void eid_nn_forward(
    const eid_neural_net_t* nn,
    const float inputs[EID_NN_INPUTS],
    float outputs[EID_NN_OUTPUTS]
) {
    float hidden[EID_NN_HIDDEN] = {0.0f};
    eid_nn_forward_recurrent(nn, inputs, hidden, outputs);
}

void eid_nn_forward_recurrent(
    const eid_neural_net_t* nn,
    const float inputs[EID_NN_INPUTS],
    float hidden_state[EID_NN_HIDDEN],
    float outputs[EID_NN_OUTPUTS]
) {
    float next_h[EID_NN_HIDDEN];
    for (int h = 0; h < EID_NN_HIDDEN; ++h) {
        float acc = nn->b_h[h];
        for (int i = 0; i < EID_NN_INPUTS; ++i) {
            acc += nn->w_ih[i * EID_NN_HIDDEN + h] * inputs[i];
        }
        for (int ph = 0; ph < EID_NN_HIDDEN; ++ph) {
            acc += nn->w_hh[ph * EID_NN_HIDDEN + h] * hidden_state[ph];
        }
        next_h[h] = tanhf(acc);
    }
    memcpy(hidden_state, next_h, sizeof(next_h));
    for (int o = 0; o < EID_NN_OUTPUTS; ++o) {
        float acc = nn->b_o[o];
        for (int h = 0; h < EID_NN_HIDDEN; ++h) {
            acc += nn->w_ho[h * EID_NN_OUTPUTS + o] * next_h[h];
        }
        outputs[o] = tanhf(acc);
    }
}
