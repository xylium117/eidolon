#ifndef EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H
#define EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H

#include <stdint.h>
#include "eidolon/core/rng.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EID_NN_INPUTS  8
#define EID_NN_HIDDEN  6
#define EID_NN_OUTPUTS 4

/**
 * Lightweight fixed-topology feed-forward neural network (8 -> 6 -> 4).
 * Total parameters: 8*6 + 6 + 6*4 + 4 = 82 floats (328 bytes, L1-cache friendly).
 *
 * Inputs:
 *   0: energy_norm [0,1]
 *   1: food_here [0,1]
 *   2: food_grad_x [-1,1]
 *   3: food_grad_y [-1,1]
 *   4: threat_dx [-1,1]
 *   5: threat_dy [-1,1]
 *   6: pheromone_here [0,1]
 *   7: toxicity_here [0,1]
 *
 * Outputs (tanh in [-1,1]):
 *   0: steer_x
 *   1: steer_y
 *   2: thrust
 *   3: emit_signal
 */
typedef struct eid_neural_net {
    float w_ih[EID_NN_INPUTS * EID_NN_HIDDEN];
    float b_h[EID_NN_HIDDEN];
    float w_ho[EID_NN_HIDDEN * EID_NN_OUTPUTS];
    float b_o[EID_NN_OUTPUTS];
} eid_neural_net_t;

void eid_nn_init_random(eid_neural_net_t* nn, eid_rng_t* rng, float scale);
void eid_nn_mutate(eid_neural_net_t* nn, float prob, float strength, eid_rng_t* rng);
void eid_nn_forward(
    const eid_neural_net_t* nn,
    const float inputs[EID_NN_INPUTS],
    float outputs[EID_NN_OUTPUTS]
);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_BEHAVIOUR_NEURAL_NETWORK_H */
