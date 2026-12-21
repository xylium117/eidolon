#include "eidolon/behaviour/utility_ai.h"

void eid_utility_evaluate(
    const eid_genome_t* genome,
    const eid_utility_inputs_t* inputs,
    eid_utility_scores_t* out_scores
) {
    float exploration = genome->genes[EID_GENE_EXPLORATION];
    float fear = genome->genes[EID_GENE_FEAR_RESPONSE];
    float aggr = genome->genes[EID_GENE_AGGRESSION];
    float food_pref = genome->genes[EID_GENE_FOOD_PREFERENCE];
    float social = genome->genes[EID_GENE_SOCIAL_ATTRACTION];
    float chem = genome->genes[EID_GENE_CHEM_SIGNALLING];

    out_scores->wander = 0.20f + 0.35f * exploration;
    out_scores->forage = (1.0f - 0.55f * food_pref) *
                         (0.65f * inputs->hunger + 0.90f * inputs->food_grad_mag);
    out_scores->flee = inputs->threat_urgency * (0.60f + 1.25f * fear);
    out_scores->hunt = inputs->prey_opportunity * (0.45f + 0.95f * food_pref) *
                       (0.35f + 0.85f * aggr) * (0.40f + 0.80f * inputs->hunger);
    out_scores->follow_signal = inputs->signal_strength * (0.25f + 0.65f * social + 0.35f * chem);
    out_scores->reproduce = inputs->ready_to_repro * 0.75f;
    out_scores->rest = (1.0f - inputs->hunger) * (1.0f - inputs->threat_urgency) * 0.22f;

    eid_extended_behaviour_t best = EID_EXT_WANDER;
    float best_score = out_scores->wander;

    if (out_scores->forage > best_score) {
        best_score = out_scores->forage;
        best = EID_EXT_FORAGE;
    }
    if (out_scores->follow_signal > best_score) {
        best_score = out_scores->follow_signal;
        best = EID_EXT_FOLLOW_SIGNAL;
    }
    if (out_scores->hunt > best_score) {
        best_score = out_scores->hunt;
        best = EID_EXT_HUNT;
    }
    if (out_scores->flee > best_score) {
        best_score = out_scores->flee;
        best = EID_EXT_FLEE;
    }
    if (out_scores->reproduce > best_score) {
        best_score = out_scores->reproduce;
        best = EID_EXT_REPRODUCE;
    }
    if (out_scores->rest > best_score) {
        best = EID_EXT_REST;
    }
    out_scores->selected = best;
}
