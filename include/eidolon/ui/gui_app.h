#ifndef EIDOLON_UI_GUI_APP_H
#define EIDOLON_UI_GUI_APP_H

#include "eidolon/core/simulation.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Launches the interactive OpenGL 4.5 + GLSL + Dear ImGui Research Workstation.
 * Returns 0 on normal exit, non-zero on initialization failure.
 */
int eid_gui_run(const eid_sim_config_t* initial_config, const char* sqlite_path);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_UI_GUI_APP_H */
