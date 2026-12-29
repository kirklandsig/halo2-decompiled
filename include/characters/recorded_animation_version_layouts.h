/* Reads the unit controls that a recording starts with. Their layout has its own version number,
   independent of the event format. */

#ifndef RECORDED_ANIMATION_VERSION_LAYOUTS_H
#define RECORDED_ANIMATION_VERSION_LAYOUTS_H

#include "base_definitions.h"

struct s_playback_unit_control_view;

/* Clears the unit's controls and reads the initial fields through the supplied version.
   The caller must provide storage for a complete s_unit_control_input and pass a version from 0 to 4.
   Version 0 uses version 1. Versions 2, 3 and 4 add trigger pull, grenade and zoom in turn.
   Skipped fields still advance cursor. Before version 3 the grenade index stays zero.
   Before version 4 zoom stays at NONE. */
void __fastcall recorded_animation_read_unit_control(
	s_playback_unit_control_view *control, byte const **cursor, byte control_version);

#endif
