/* Scripts place the camera at a scenario point, pan between points, play an animation or look through a
   unit's eyes. The functions below start the first three. The script command hs_camera_use_first_person
   (hs_game_evaluators.cpp) starts the last one itself.
   The game also finds the part of the level that determines camera visibility and requests
   resources visible from camera points and animation frames. */

#ifndef CUTSCENE_CAMERA_MOTION_H
#define CUTSCENE_CAMERA_MOTION_H

#include "base_definitions.h"

struct s_observer_command;

/* Starts the named animation at 30 frames per second if found. A unit playing a scripted animation
   supplies the clock, otherwise game time does. A cutscene flag is a position and facing direction in the
   scenario. It places the camera path in the world.
   unit_index and cutscene_flag_index may each be NONE. */
void __fastcall camera_scripting_start_animation(
	long animation_graph_index, long animation_name, long unit_index, short cutscene_flag_index);

/* Requests resources for the clusters (parts of the level) visible from a cutscene camera point.
   Ignores invalid point indices. */
void __fastcall camera_scripting_point_request_resources(short camera_point_index);

/* Moves the camera to a cutscene camera point over ticks in thirtieths of a second.
   A point can follow an object (NONE for no object). Ignores invalid point indices. */
void __fastcall camera_scripting_set_point(short camera_point_index, short ticks, long object_index);

/* Starts a pan at constant speed from the camera point that was set last to another, over a time in
   thirtieths of a second. Positive ticks require a valid point index. Zero or negative ticks pass
   straight through to camera_scripting_set_point. */
void __fastcall camera_scripting_pan_to_point(short camera_point_index, short ticks);

/* Cuts to the first point and pans to the second. If the first point index is invalid, the pan
   starts from the stored camera position and orientation. The speed changes evenly from the start
   rate to peak speed, holds there, then changes evenly to the end rate. All times are in thirtieths
   of a second. Rates are multiples of peak speed. If the duration rounds to
   no ticks, or the times and rates of speeding up and slowing down leave next to no distance to cover,
   the game calls camera_scripting_pan_to_point with the original ticks. Positive ticks require a valid target index. */
void __fastcall camera_scripting_pan_between_points(
	short camera_point_index, short target_point_index, short ticks, short acceleration_ticks,
	real start_rate, short deceleration_ticks, real end_rate);

/* Requests resources visible at a camera animation frame, counted at 30 frames per second. The optional
   object transform applies first, then the optional cutscene flag transform. NONE skips either transform.
   A missing animation makes no request. */
void __fastcall camera_scripting_frame_request_resources(
	long animation_graph_index, long animation_name, long object_index, short cutscene_flag_index,
	long frame);

/* Returns the cluster the game uses to determine visibility for the scripted camera, or NONE.
   A cluster is a part of the level. The game looks up in the level's tables which other clusters
   can be seen from it. Point mode uses the stored position without applying a live object transform.
   A pan uses its destination. Animation and first-person modes use the current view. */
long __fastcall camera_scripting_cluster_get(void);

/* Fills in command with the view of the scripted camera. The camera observer then moves the camera toward
   that view over a blend time. A pause holds the blend unless first-person mode finds its unit.
   If a point still follows an object and that object is missing, the view stays unset.
   The same applies to a missing first-person unit or named animation.
   Only a playing cutscene can override the field of view. */
void __stdcall camera_scripting_on_director_update(
	long unused_camera_state, long unused_camera_input, s_observer_command *command);

#endif
