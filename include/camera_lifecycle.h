/* The record of the scripted camera, which level scripts control, and the functions that set up and clear the cameras.
   Startup and map changes reset the local cameras. The scripted camera keeps its view in saved game state. */

#ifndef CAMERA_LIFECYCLE_H
#define CAMERA_LIFECYCLE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

enum { k_camera_scripting_state_bytes = 0x78 };

/* The speed of a camera pan over its time: it changes evenly from the start rate to the peak, holds that,
   and changes evenly to the end rate. A rate is the part of the way covered in one tick. acceleration and
   deceleration are half the change of the rate per tick, since they are multiplied by the ticks squared. */
struct s_camera_velocity_profile
{
	real start_rate;
	real peak_rate;
	real acceleration;
	real deceleration;
	short acceleration_ticks;
	short deceleration_ticks;
	short total_ticks;
	bool valid;
};

/* How a camera goes with the object it was placed by (s_camera_point_state::type). */
enum e_camera_point_type
{
	_camera_point_moves_and_turns = 0,
	_camera_point_moves, /* it is turned with the object once, then only moves with it */
	_camera_point_moves_sideways, /* turned once, then it follows only on the line through initial_object_position along right */
	_camera_point_stays /* it is placed by the object once and then stays there */
};

/* The state of the point mode. type is an e_camera_point_type. right is
   forward crossed with up, only the line it lies on matters. */
struct s_camera_point_state
{
	short point_index;
	short type;
	vector3f initial_object_position;
	vector3f right;
};

/* The state of the pan mode: where the pan ends, and when it started. It starts from the camera point that
   was set last. */
struct s_camera_pan_state
{
	point3f position;
	quaternionf rotation;
	long start_time;
	s_camera_velocity_profile profile;
};

/* The state of the animation mode: which animation of a graph moves the camera, since when, and the cutscene flag
   that it is placed by, or NONE. */
struct s_camera_animation_state
{
	long start_time;
	long graph_tag_index;
	long animation_name;
	short cutscene_flag_index;
};

/* The scripted camera. Its mode selects the settings of a point, a pan or an animation at the end of the record.
   The first-person mode uses none of these and looks through the eyes of the unit in object_index.
   The game loop advances the field of view in seconds and counts down the ticks on a point or animation. */
struct s_camera_scripting_storage
{
	bool is_enabled;
	bool has_new_command; /* Cleared when the director takes the command. */
	short mode; /* See camera_scripting_view.h. */
	struct
	{
		real time; /* Seconds since the change began. */
		real duration; /* Seconds. */
		real start; /* Radians. */
		real target; /* Radians. Zero or a camera outside a playing cutscene uses the default angle. */
	} field_of_view;
	long ticks; /* Time left for a point transition or animation. Pans use their own clock. */
	point3f position;
	vector3f forward;
	vector3f up;
	long object_index; /* Object to follow, unit whose animation supplies the time or whose eyes we use, or NONE. */
	union
	{
		s_camera_point_state point;
		s_camera_pan_state pan;
		s_camera_animation_state animation;
	};
};
CHECK_SIZE(s_camera_scripting_storage, k_camera_scripting_state_bytes);
CHECK_OFFSET(s_camera_scripting_storage, field_of_view, 4);
CHECK_OFFSET(s_camera_scripting_storage, object_index, 0x3c);
CHECK_OFFSET(s_camera_scripting_storage, ticks, 0x14);
CHECK_OFFSET(s_camera_scripting_storage, point, 0x40);

extern s_camera_scripting_storage *g_camera_scripting_globals;

/* Clears the local camera entries and allocates the scripted camera's state (g_camera_scripting_globals)
   and its enable flag (g_camera_scripting_enabled in globals.h). Both lie
   in the game state, so they are saved and restored with the game. */
void camera_initialize(void);

/* Clears the local cameras and the separate enable flag g_camera_scripting_enabled when leaving a map.
   Leaves g_camera_scripting_globals and its is_enabled field intact. */
void camera_clear_map_state(void);

#endif
