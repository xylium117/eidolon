#ifndef EIDOLON_BEHAVIOUR_UTILITY_AI_H
#define EIDOLON_BEHAVIOUR_UTILITY_AI_H

#include "eidolon/core/types.h"
#include "eidolon/genetics/genome.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_extended_behaviour {
    EID_EXT_WANDER = 0,
    EID_EXT_FORAGE = 1,
    EID_EXT_REST = 2,
    EID_EXT_REPRODUCE = 3,
    EID_EXT_FLEE = 4,
    EID_EXT_HUNT = 5,
    EID_EXT_FOLLOW_SIGNAL = 6
} eid_extended_behaviour_t;

typedef struct eid_utility_inputs {
    float hunger;           /* 1 - energy_norm in [0, 1] */
    float food_grad_mag;    /* magnitude of local nutrient gradient */
    float threat_urgency;   /* [0, 1] proximity to larger predator */
    float prey_opportunity; /* [0, 1] proximity to edible prey */
    float signal_strength;  /* [0, 1] local chemical signal gradient */
    float ready_to_repro;   /* 1.0 if energy >= repro_threshold */
} eid_utility_inputs_t;

typedef struct eid_utility_scores {
    float wander;
    float forage;
    float flee;
    float hunt;
    float follow_signal;
    float reproduce;
    float rest;
    eid_extended_behaviour_t selected;
} eid_utility_scores_t;

void eid_utility_evaluate(const eid_genome_t* genome, const eid_utility_inputs_t* inputs,
                          eid_utility_scores_t* out_scores);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_BEHAVIOUR_UTILITY_AI_H */
