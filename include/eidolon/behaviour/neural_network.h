#ifndef EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H
#define EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H

#include "eidolon/core/rng.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EID_NN_INPUTS 8
#define EID_NN_HIDDEN 6
#define EID_NN_OUTPUTS 4

/**
 * Lightweight evolvable-topology recurrent neural network (8 + 6 recurrent -> 6 -> 4).
 * Supports NEAT-style synapse masks (108 possible connections) with structural
 * add/prune mutations and metabolic ATP cost proportional to active_synapses.
 */
typedef struct eid_neural_net {
    float w_ih[EID_NN_INPUTS * EID_NN_HIDDEN];
    float w_hh[EID_NN_HIDDEN * EID_NN_HIDDEN];
    float b_h[EID_NN_HIDDEN];
    float w_ho[EID_NN_HIDDEN * EID_NN_OUTPUTS];
    float b_o[EID_NN_OUTPUTS];
    uint8_t mask_ih[EID_NN_INPUTS * EID_NN_HIDDEN];
    uint8_t mask_hh[EID_NN_HIDDEN * EID_NN_HIDDEN];
    uint8_t mask_ho[EID_NN_HIDDEN * EID_NN_OUTPUTS];
    uint16_t active_synapses;
} eid_neural_net_t;

void eid_nn_init_random(eid_neural_net_t* nn, eid_rng_t* rng, float scale);
void eid_nn_mutate(eid_neural_net_t* nn, float prob, float strength, eid_rng_t* rng);
void eid_nn_crossover(const eid_neural_net_t* a, const eid_neural_net_t* b, eid_neural_net_t* out,
                      eid_rng_t* rng);
void eid_nn_forward(const eid_neural_net_t* nn, const float inputs[EID_NN_INPUTS],
                    float outputs[EID_NN_OUTPUTS]);
void eid_nn_forward_recurrent(const eid_neural_net_t* nn, const float inputs[EID_NN_INPUTS],
                              float hidden_state[EID_NN_HIDDEN], float outputs[EID_NN_OUTPUTS]);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H */
