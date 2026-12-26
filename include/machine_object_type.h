/* Doors and gears move with their physics bodies. Animated objects also use these callbacks to play sounds,
   trigger effects and take footsteps. */

#ifndef MACHINE_OBJECT_TYPE_H
#define MACHINE_OBJECT_TYPE_H

#include "base_definitions.h"

struct s_animation_frame_event;
struct s_machine_type_definition;

extern s_machine_type_definition g_object_type_machine;

/* Drives each keyframed body from its first node. Snapping clears velocity and sets the pose immediately,
   otherwise the body moves into place in one tick. Requires a physics component and bound transforms. */
void __fastcall machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately);

/* Writes the phantom active flag, speed ratio or activity level as a real from 0 to 1 and reports whether it is
   positive. Returns false without writing either output for an unknown key or absent physics component. */
bool __stdcall machine_query_function_value(long object_index, long key, long value_address, long positive_address);

/* Plays a sound at a marker or starts an effect on the object. Player-controlled units hear the sound only if
   the event permits it. Other events go to the biped footstep handler. The frame argument is unused. */
void __stdcall object_play_animation_event(long object_index, real frame, s_animation_frame_event const *event);

#endif
