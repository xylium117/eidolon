#include "eidolon/core/timestep.h"

void eid_timestep_init(eid_timestep_t* ts, double tick_rate_hz) {
    if (tick_rate_hz <= 0.0) {
        tick_rate_hz = 60.0;
    }
    ts->fixed_dt = 1.0 / tick_rate_hz;
    ts->accumulator = 0.0;
    ts->max_frame_dt = 0.25;
    ts->tick = 0;
    ts->elapsed_time = 0.0;
    ts->time_scale = 1.0;
}

uint32_t eid_timestep_advance(eid_timestep_t* ts, double frame_dt) {
    if (frame_dt < 0.0) {
        frame_dt = 0.0;
    }
    if (frame_dt > ts->max_frame_dt) {
        frame_dt = ts->max_frame_dt;
    }
    ts->accumulator += frame_dt * ts->time_scale;
    uint32_t steps = 0;
    while (ts->accumulator >= ts->fixed_dt) {
        ts->accumulator -= ts->fixed_dt;
        steps += 1U;
    }
    return steps;
}

void eid_timestep_commit_tick(eid_timestep_t* ts) {
    ts->tick += 1ULL;
    ts->elapsed_time += ts->fixed_dt;
}

void eid_timestep_reset(eid_timestep_t* ts) {
    ts->accumulator = 0.0;
    ts->tick = 0;
    ts->elapsed_time = 0.0;
}
