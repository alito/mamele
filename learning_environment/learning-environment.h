#ifndef LE_H
#define LE_H

#include "learning-environment-common.h"

#include "machine.h"
#include "input.h"
#include "video.h"

#include "mameleconfig.h"

// Render and return the video manager's snapshot when the agent needs a frame.
using le_snapshot_renderer = const bitmap_rgb32 &(*)(video_manager &);

#if MAMELE_ENABLED
int le_init(const running_machine &machine);
void le_close_display (const running_machine &machine);
void le_update_display(video_manager &video, le_snapshot_renderer render_snapshot);
s32 le_get_input_code_value(input_code code);

/* This function has to be implemented by every automatic controller module.  It returns an 
le_functions structure, which is a bunch of function pointers to what should be called to update, 
get actions, check if we should reset and shutdown.  NULL can be returned for any of them */
le_functions le_get_functions(void);
#else
// The emulator uses the same hooks in a plain MAME build. These require no agent library.
inline int le_init(const running_machine &) { return 0; }
inline void le_close_display(const running_machine &) { }
inline void le_update_display(video_manager &, le_snapshot_renderer) { }
inline s32 le_get_input_code_value(input_code) { return 0; }
#endif

#endif

