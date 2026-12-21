#include "eidolon/rendering/render_state.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float clamp01(float v) {
    if (v < 0.0f)
        return 0.0f;
    if (v > 1.0f)
        return 1.0f;
    return v;
}

void eid_camera_init(eid_camera_t* cam, float world_w, float world_h, float vp_w, float vp_h) {
    if (!cam)
        return;
    cam->center_x = world_w * 0.5f;
    cam->center_y = world_h * 0.5f;
    cam->viewport_w = (vp_w > 1.0f) ? vp_w : 1280.0f;
    cam->viewport_h = (vp_h > 1.0f) ? vp_h : 720.0f;
    float zx = cam->viewport_w / ((world_w > 1.0f) ? world_w : 1.0f);
    float zy = cam->viewport_h / ((world_h > 1.0f) ? world_h : 1.0f);
    cam->zoom = (zx < zy) ? zx : zy;
    if (cam->zoom <= 0.0f)
        cam->zoom = 1.0f;
}

void eid_camera_pan(eid_camera_t* cam, float dx_world, float dy_world) {
    if (!cam)
        return;
    cam->center_x += dx_world;
    cam->center_y += dy_world;
}

void eid_camera_zoom_at(eid_camera_t* cam, float factor, float screen_x, float screen_y) {
    if (!cam || factor <= 0.0f)
        return;
    eid_vec2_t before = eid_camera_screen_to_world(cam, screen_x, screen_y);
    cam->zoom *= factor;
    if (cam->zoom < 0.05f)
        cam->zoom = 0.05f;
    else if (cam->zoom > 64.0f)
        cam->zoom = 64.0f;
    eid_vec2_t after = eid_camera_screen_to_world(cam, screen_x, screen_y);
    cam->center_x += before.x - after.x;
    cam->center_y += before.y - after.y;
}

eid_vec2_t eid_camera_screen_to_world(const eid_camera_t* cam, float screen_x, float screen_y) {
    float wx = cam->center_x + (screen_x - cam->viewport_w * 0.5f) / cam->zoom;
    float wy = cam->center_y + (cam->viewport_h * 0.5f - screen_y) / cam->zoom;
    return eid_vec2_make(wx, wy);
}

eid_vec2_t eid_camera_world_to_screen(const eid_camera_t* cam, float world_x, float world_y) {
    float sx = (world_x - cam->center_x) * cam->zoom + cam->viewport_w * 0.5f;
    float sy = cam->viewport_h * 0.5f - (world_y - cam->center_y) * cam->zoom;
    return eid_vec2_make(sx, sy);
}

eid_status_t eid_render_snapshot_init(eid_render_snapshot_t* snap, uint32_t capacity) {
    if (!snap || capacity == 0U)
        return EID_ERR_INVALID_ARG;
    memset(snap, 0, sizeof(*snap));
    snap->instances = (eid_organism_instance_t*)calloc(capacity, sizeof(eid_organism_instance_t));
    if (!snap->instances)
        return EID_ERR_OUT_OF_MEMORY;
    snap->capacity = capacity;
    return EID_OK;
}

void eid_render_snapshot_destroy(eid_render_snapshot_t* snap) {
    if (!snap)
        return;
    free(snap->instances);
    memset(snap, 0, sizeof(*snap));
}

static float species_to_hue(uint32_t species_id) {
    float x = (float)(species_id * 2654435761U) * (1.0f / 4294967296.0f);
    return x - floorf(x);
}

uint32_t eid_render_snapshot_build(eid_render_snapshot_t* snap, const eid_organism_store_t* store,
                                   uint64_t tick, eid_vis_mode_t vis_mode) {
    if (!snap || !snap->instances || !store)
        return 0U;
    uint32_t out = 0U;
    for (uint32_t i = 0; i < store->high_water && out < snap->capacity; ++i) {
        if (!store->pool.alive[i])
            continue;
        float max_e = (store->max_energy[i] > 1e-4f) ? store->max_energy[i] : 1.0f;
        float gut_cap = (store->body_size[i] > 1e-3f) ? (20.0f * store->body_size[i]) : 20.0f;

        eid_organism_instance_t* inst = &snap->instances[out++];
        inst->pos_x = store->pos_x[i];
        inst->pos_y = store->pos_y[i];
        inst->vel_x = store->vel_x[i];
        inst->vel_y = store->vel_y[i];
        inst->radius = 2.2f * store->body_size[i];
        inst->energy_norm = clamp01(store->energy[i] / max_e);
        inst->health = store->health[i];
        inst->species_hue = species_to_hue(store->species_id[i]);
        inst->food_pref = store->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];
        inst->behaviour = (float)store->behaviour[i];
        inst->armor = store->genomes[i].genes[EID_GENE_ARMOR];
        inst->infected = store->infected[i] ? 1.0f : 0.0f;
        inst->detritivory = store->genomes[i].genes[EID_GENE_DETRITIVORY];
        inst->camouflage = store->genomes[i].genes[EID_GENE_CAMOUFLAGE];
        inst->gut_norm = clamp01(store->gut_food[i] / gut_cap);
        inst->growth_stage = store->growth_stage[i];
        inst->segments = store->genomes[i].genes[EID_GENE_SEGMENTS];
        inst->fin_size = store->genomes[i].genes[EID_GENE_FIN_SIZE];
        inst->sleep_state = (float)store->sleep_state[i];
        inst->species_id = store->species_id[i];
    }
    snap->count = out;
    snap->tick = tick;
    snap->vis_mode = vis_mode;
    return out;
}

eid_handle_t eid_pick_organism(const eid_organism_store_t* store, float world_x, float world_y,
                               float pick_radius) {
    eid_handle_t best = eid_handle_invalid();
    if (!store || pick_radius <= 0.0f)
        return best;
    float best_d2 = pick_radius * pick_radius;
    for (uint32_t i = 0; i < store->high_water; ++i) {
        if (!store->pool.alive[i])
            continue;
        float dx = store->pos_x[i] - world_x;
        float dy = store->pos_y[i] - world_y;
        float d2 = dx * dx + dy * dy;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best.index = i;
            best.generation = store->pool.generations[i];
        }
    }
    return best;
}
