/* First-person views, camera commands and player look controls. */

#ifndef UNIT_CAMERAS_H
#define UNIT_CAMERAS_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_observer_command;

void __fastcall camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward);

/* Uses the unit's aim for the first person command unless a seat marker overrides it. */
void __fastcall camera_build_unit_view_command(long object_index, s_observer_command *command);

/* The local player index at the start of input selects the view angles. */
void __stdcall camera_apply_player_look(void *previous_fov, void *input, s_observer_command *command);

/* Gets the following view of a unit: the point of its camera track that goes with its pitch, turned with
   it and added to its eye, and the direction it aims in. Bit 17 of the unit's state flags picks the
   alternate track. */
void __fastcall camera_get_follow_view(long unit_index, point3f *position, vector3f *forward);

/* Pitch selects a track point whose distance and scaled offset place the following camera. */
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *output);

extern real g_camera_first_person_fov_scale;

#endif
