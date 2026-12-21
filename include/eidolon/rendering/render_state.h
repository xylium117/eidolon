#ifndef EIDOLON_RENDERING_RENDER_STATE_H
#define EIDOLON_RENDERING_RENDER_STATE_H

#include "eidolon/core/types.h"
#include "eidolon/organism/organism.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_vis_mode {
    EID_VIS_NATURAL = 0,
    EID_VIS_SPECIES = 1,
    EID_VIS_GENETIC_SIMILARITY = 2,
    EID_VIS_ENERGY = 3,
    EID_VIS_POPULATION_DENSITY = 4,
    EID_VIS_RESOURCES = 5,
    EID_VIS_CHEMICAL_FIELDS = 6,
    EID_VIS_TEMPERATURE = 7,
    EID_VIS_TOXICITY = 8,
    EID_VIS_BEHAVIOUR = 9,
    EID_VIS_LINEAGE = 10,
    EID_VIS_PREDATOR_PREY = 11
} eid_vis_mode_t;

/**
 * Tightly packed per-instance GPU vertex attribute struct for anatomical SDF rendering.
 */
typedef struct eid_organism_instance {
    float pos_x;
    float pos_y;
    float vel_x;
    float vel_y;
    float radius;
    float energy_norm;
    float health;
    float species_hue;
    float food_pref;
    float behaviour;
    float armor;
    float infected;
    float detritivory;
    float camouflage;
    float gut_norm;
    float growth_stage;
    float segments;
    float fin_size;
    float sleep_state;
    uint32_t species_id;
} eid_organism_instance_t;

typedef struct eid_camera {
    float center_x;
    float center_y;
    float zoom;
    float viewport_w;
    float viewport_h;
} eid_camera_t;

typedef struct eid_render_snapshot {
    eid_organism_instance_t* instances;
    uint32_t capacity;
    uint32_t count;
    uint64_t tick;
    eid_vis_mode_t vis_mode;
} eid_render_snapshot_t;

void eid_camera_init(eid_camera_t* cam, float world_w, float world_h, float vp_w, float vp_h);
void eid_camera_pan(eid_camera_t* cam, float dx_world, float dy_world);
void eid_camera_zoom_at(eid_camera_t* cam, float factor, float screen_x, float screen_y);
eid_vec2_t eid_camera_screen_to_world(const eid_camera_t* cam, float screen_x, float screen_y);
eid_vec2_t eid_camera_world_to_screen(const eid_camera_t* cam, float world_x, float world_y);

eid_status_t eid_render_snapshot_init(eid_render_snapshot_t* snap, uint32_t capacity);
void eid_render_snapshot_destroy(eid_render_snapshot_t* snap);
uint32_t eid_render_snapshot_build(eid_render_snapshot_t* snap, const eid_organism_store_t* store,
                                   uint64_t tick, eid_vis_mode_t vis_mode);

eid_handle_t eid_pick_organism(const eid_organism_store_t* store, float world_x, float world_y,
                               float pick_radius);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_RENDERING_RENDER_STATE_H */
