/* Machine callbacks turn device power and position into motion for doors and gears. */

#ifndef MACHINE_OBJECT_TYPE_H
#define MACHINE_OBJECT_TYPE_H

#include "base_definitions.h"

struct s_animation_frame_event;
struct s_machine_type_definition;

void __fastcall machine_keyframe_rigid_bodies(long machine_index, bool snap_immediately);

/* A named machine function can report a phantom flag, speed ratio or activity level. The last two arguments
   are addresses for the result and whether it exceeds zero. */
bool __stdcall machine_query_function_value(long object_index, long key, long value_address, long positive_address);

/* Animation events can play sounds, start effects or pass a footstep to a biped. */
void __stdcall object_play_animation_event(long object_index, real frame, s_animation_frame_event const *event);

extern s_machine_type_definition g_object_type_machine;

#endif
