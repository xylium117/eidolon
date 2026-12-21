#include "eidolon/behaviour/neural_network.h"

#include <math.h>
#include <string.h>

static float clamp_w(float v, float lim) {
    if (v < -lim)
        return -lim;
    if (v > lim)
        return lim;
    return v;
}

static uint16_t recount_synapses(const eid_neural_net_t* nn) {
    uint16_t count = 0U;
    for (int i = 0; i < EID_NN_INPUTS * EID_NN_HIDDEN; ++i) {
        count += (uint16_t)(nn->mask_ih[i] ? 1U : 0U);
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_HIDDEN; ++i) {
        count += (uint16_t)(nn->mask_hh[i] ? 1U : 0U);
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_OUTPUTS; ++i) {
        count += (uint16_t)(nn->mask_ho[i] ? 1U : 0U);
    }
    return count;
}

void eid_nn_init_random(eid_neural_net_t* nn, eid_rng_t* rng, float scale) {
    if (!nn || !rng)
        return;
    if (scale <= 0.0f)
        scale = 0.5f;
    for (int i = 0; i < EID_NN_INPUTS * EID_NN_HIDDEN; ++i) {
        nn->w_ih[i] = eid_rng_gaussian(rng, 0.0f, scale);
        nn->mask_ih[i] = (eid_rng_float01(rng) < 0.78f) ? 1U : 0U;
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_HIDDEN; ++i) {
        nn->w_hh[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.35f);
        nn->mask_hh[i] = (eid_rng_float01(rng) < 0.45f) ? 1U : 0U;
    }
    for (int i = 0; i < EID_NN_HIDDEN; ++i) {
        nn->b_h[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.25f);
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_OUTPUTS; ++i) {
        nn->w_ho[i] = eid_rng_gaussian(rng, 0.0f, scale);
        nn->mask_ho[i] = (eid_rng_float01(rng) < 0.80f) ? 1U : 0U;
    }
    for (int i = 0; i < EID_NN_OUTPUTS; ++i) {
        nn->b_o[i] = eid_rng_gaussian(rng, 0.0f, scale * 0.25f);
    }
    nn->active_synapses = recount_synapses(nn);
    if (nn->active_synapses == 0U) {
        nn->mask_ih[0] = 1U;
        nn->mask_ho[0] = 1U;
        nn->active_synapses = 2U;
    }
}

static void mutate_weight_array(float* arr, size_t count, float prob, float strength, float max_w,
                                eid_rng_t* rng) {
    for (size_t i = 0; i < count; ++i) {
        if (eid_rng_float01(rng) < prob) {
            arr[i] = clamp_w(arr[i] + eid_rng_gaussian(rng, 0.0f, strength), max_w);
        }
    }
}

void eid_nn_mutate(eid_neural_net_t* nn, float prob, float strength, eid_rng_t* rng) {
    if (!nn || !rng || prob <= 0.0f || strength <= 0.0f)
        return;
    const float max_w = 4.0f;
    mutate_weight_array(nn->w_ih, EID_NN_INPUTS * EID_NN_HIDDEN, prob, strength, max_w, rng);
    mutate_weight_array(nn->w_hh, EID_NN_HIDDEN * EID_NN_HIDDEN, prob, strength, max_w, rng);
    mutate_weight_array(nn->b_h, EID_NN_HIDDEN, prob, strength, max_w, rng);
    mutate_weight_array(nn->w_ho, EID_NN_HIDDEN * EID_NN_OUTPUTS, prob, strength, max_w, rng);
    mutate_weight_array(nn->b_o, EID_NN_OUTPUTS, prob, strength, max_w, rng);

    /* NEAT-style structural add/prune mutation (0.04 probability per genome mutation) */
    if (eid_rng_float01(rng) < 0.04f) {
        const uint32_t n_ih = EID_NN_INPUTS * EID_NN_HIDDEN;
        const uint32_t n_hh = EID_NN_HIDDEN * EID_NN_HIDDEN;
        const uint32_t n_ho = EID_NN_HIDDEN * EID_NN_OUTPUTS;
        uint32_t idx = eid_rng_bounded_u32(rng, n_ih + n_hh + n_ho);
        uint16_t cur_active = recount_synapses(nn);
        if (idx < n_ih) {
            if (nn->mask_ih[idx]) {
                if (cur_active > 4U)
                    nn->mask_ih[idx] = 0U;
            } else {
                nn->mask_ih[idx] = 1U;
                if (fabsf(nn->w_ih[idx]) < 0.05f) {
                    nn->w_ih[idx] = clamp_w(eid_rng_gaussian(rng, 0.0f, 0.5f), max_w);
                }
            }
        } else if (idx < n_ih + n_hh) {
            uint32_t j = idx - n_ih;
            if (nn->mask_hh[j]) {
                if (cur_active > 4U)
                    nn->mask_hh[j] = 0U;
            } else {
                nn->mask_hh[j] = 1U;
                if (fabsf(nn->w_hh[j]) < 0.05f) {
                    nn->w_hh[j] = clamp_w(eid_rng_gaussian(rng, 0.0f, 0.25f), max_w);
                }
            }
        } else {
            uint32_t j = idx - n_ih - n_hh;
            if (nn->mask_ho[j]) {
                if (cur_active > 4U)
                    nn->mask_ho[j] = 0U;
            } else {
                nn->mask_ho[j] = 1U;
                if (fabsf(nn->w_ho[j]) < 0.05f) {
                    nn->w_ho[j] = clamp_w(eid_rng_gaussian(rng, 0.0f, 0.5f), max_w);
                }
            }
        }
    }
    nn->active_synapses = recount_synapses(nn);
}

static void crossover_float_array(const float* fa, const float* fb, float* fo, size_t count,
                                  eid_rng_t* rng) {
    for (size_t i = 0; i < count; ++i) {
        bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1U) == 0U);
        fo[i] = take_a ? fa[i] : fb[i];
    }
}

void eid_nn_crossover(const eid_neural_net_t* a, const eid_neural_net_t* b, eid_neural_net_t* out,
                      eid_rng_t* rng) {
    if (!a || !b || !out)
        return;
    crossover_float_array(a->w_ih, b->w_ih, out->w_ih, EID_NN_INPUTS * EID_NN_HIDDEN, rng);
    crossover_float_array(a->w_hh, b->w_hh, out->w_hh, EID_NN_HIDDEN * EID_NN_HIDDEN, rng);
    crossover_float_array(a->b_h, b->b_h, out->b_h, EID_NN_HIDDEN, rng);
    crossover_float_array(a->w_ho, b->w_ho, out->w_ho, EID_NN_HIDDEN * EID_NN_OUTPUTS, rng);
    crossover_float_array(a->b_o, b->b_o, out->b_o, EID_NN_OUTPUTS, rng);
    for (int i = 0; i < EID_NN_INPUTS * EID_NN_HIDDEN; ++i) {
        bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1) == 0);
        out->mask_ih[i] = take_a ? a->mask_ih[i] : b->mask_ih[i];
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_HIDDEN; ++i) {
        bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1) == 0);
        out->mask_hh[i] = take_a ? a->mask_hh[i] : b->mask_hh[i];
    }
    for (int i = 0; i < EID_NN_HIDDEN * EID_NN_OUTPUTS; ++i) {
        bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1) == 0);
        out->mask_ho[i] = take_a ? a->mask_ho[i] : b->mask_ho[i];
    }
    out->active_synapses = recount_synapses(out);
}

void eid_nn_forward(const eid_neural_net_t* nn, const float inputs[EID_NN_INPUTS],
                    float outputs[EID_NN_OUTPUTS]) {
    float hidden[EID_NN_HIDDEN] = {0.0f};
    eid_nn_forward_recurrent(nn, inputs, hidden, outputs);
}

void eid_nn_forward_recurrent(const eid_neural_net_t* nn, const float inputs[EID_NN_INPUTS],
                              float hidden_state[EID_NN_HIDDEN], float outputs[EID_NN_OUTPUTS]) {
    float next_h[EID_NN_HIDDEN];
    for (int h = 0; h < EID_NN_HIDDEN; ++h) {
        float acc = nn->b_h[h];
        for (int i = 0; i < EID_NN_INPUTS; ++i) {
            int idx = i * EID_NN_HIDDEN + h;
            if (nn->mask_ih[idx]) {
                acc += nn->w_ih[idx] * inputs[i];
            }
        }
        for (int ph = 0; ph < EID_NN_HIDDEN; ++ph) {
            int idx = ph * EID_NN_HIDDEN + h;
            if (nn->mask_hh[idx]) {
                acc += nn->w_hh[idx] * hidden_state[ph];
            }
        }
        next_h[h] = tanhf(acc);
    }
    memcpy(hidden_state, next_h, sizeof(next_h));
    for (int o = 0; o < EID_NN_OUTPUTS; ++o) {
        float acc = nn->b_o[o];
        for (int h = 0; h < EID_NN_HIDDEN; ++h) {
            int idx = h * EID_NN_OUTPUTS + o;
            if (nn->mask_ho[idx]) {
                acc += nn->w_ho[idx] * next_h[h];
            }
        }
        outputs[o] = tanhf(acc);
    }
}
