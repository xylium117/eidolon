#ifndef EIDOLON_CORE_TIMESTEP_H
#define EIDOLON_CORE_TIMESTEP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_timestep {
    double fixed_dt;
    double accumulator;
    double max_frame_dt;
    uint64_t tick;
    double elapsed_time;
    double time_scale;
} eid_timestep_t;

void eid_timestep_init(eid_timestep_t* ts, double tick_rate_hz);
uint32_t eid_timestep_advance(eid_timestep_t* ts, double frame_dt);
void eid_timestep_commit_tick(eid_timestep_t* ts);
void eid_timestep_reset(eid_timestep_t* ts);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_TIMESTEP_H */
