/* Reads the unit control that a recorded animation starts with. */

#ifndef RECORDED_ANIMATION_VERSION_LAYOUTS_H
#define RECORDED_ANIMATION_VERSION_LAYOUTS_H

#include "base_definitions.h"

struct playback_unit_control_view;

/* Clears the control, fills it with the fields of all versions up to the recording's own and moves the
   cursor past them. Version 0 is read as version 1. Recordings before version 4 have no zoom level and
   keep NONE. */
void __fastcall recorded_animation_read_unit_control(
	playback_unit_control_view *control, byte const **cursor, byte version);

#endif
