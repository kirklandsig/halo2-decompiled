/* Scripts place the camera at a scenario point, pan between points, play an animation or look through a
   unit's eyes. */

#ifndef CUTSCENE_CAMERA_MOTION_H
#define CUTSCENE_CAMERA_MOTION_H

#include "base_definitions.h"

struct s_observer_command;

/* Starts a named camera animation, 30 frames to the second. If a unit is given and plays a scripted
   animation, the camera keeps to the time of that animation. A cutscene flag moves the animation to its
   place. */
void __fastcall camera_scripting_start_animation(
	long animation_graph_index, long animation_name, long unit_index, short cutscene_flag_index);

/* Requests resources for the clusters visible from a cutscene camera point. */
void __fastcall camera_scripting_point_request_resources(short camera_point_index);

/* Moves the camera to a cutscene camera point over a time in thirtieths of a second. */
void __fastcall camera_scripting_set_point(short camera_point_index, short ticks, long object_index);

/* Starts a pan at constant speed from the camera point that was set last to another, over a time in
   thirtieths of a second. With a time of zero or less it cuts to the point. */
void __fastcall camera_scripting_pan_to_point(short camera_point_index, short ticks);

/* Cuts to the first point and pans to the second. */
void __fastcall camera_scripting_pan_between_points(
	short camera_point_index, short target_point_index, short ticks, short acceleration_ticks,
	real start_rate, short deceleration_ticks, real end_rate);

/* Requests resources visible at a camera animation frame, counted at 30 frames per second. The optional
   object transform applies first, followed by the optional cutscene flag transform. */
void __fastcall camera_scripting_frame_request_resources(
	long animation_graph_index, long animation_name, long object_index, short cutscene_flag_index,
	long frame);

/* Returns a structure BSP cluster or NONE. Point mode uses the stored position without applying a live
   object transform. A pan uses its destination. Animation and first-person modes use the current view. */
long __fastcall camera_scripting_cluster_get(void);

/* Builds the observer command for the scripted view. */
void __stdcall camera_scripting_on_director_update(long user_index, long unused, s_observer_command *command);

#endif
