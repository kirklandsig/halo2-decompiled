/* What passes between the cameras and the camera observer: the input that a camera gets for each update, and
   the command by which it says what the player should see. */

#ifndef CAMERA_COMMAND_H
#define CAMERA_COMMAND_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The input of one local player for one update. The free and the orbit camera turn and move by it. */
struct s_camera_update_input
{
	long local_player_index;
	byte is_active;
	byte unknown05[3];
	real elapsed_seconds;
	real yaw;
	real pitch;
	real roll;
	real move_forward;
	real move_left;
	real move_up;
	real zoom;
	byte unknown28[4];
};
CHECK_SIZE(s_camera_update_input, 0x2c);

/* s_observer_command::flags */
enum e_camera_command_flags
{
	_camera_command_sets_view_bit = 0,
	_camera_command_cuts_bit = 3, /* shows the view at once, without a blend */
	_camera_command_ignores_walls_bit = 4,
	_camera_command_uses_object_matrix_bit = 6,
	k_camera_command_sets_view_flag = 1 << _camera_command_sets_view_bit,
	k_camera_command_cuts_flag = 1 << _camera_command_cuts_bit,
	k_camera_command_ignores_walls_flag = 1 << _camera_command_ignores_walls_bit,
	k_camera_command_holds_blend_flag = 1 << 5,       /* the blend stands still */
	k_camera_command_uses_object_matrix_flag = 1 << _camera_command_uses_object_matrix_bit /* position and axes are relative to object_matrix */
};

/* The channels of a view. Each can take its own time for the blend. */
enum e_camera_channel
{
	_camera_channel_position = 0,
	_camera_channel_offset,
	_camera_channel_screen_shift,
	_camera_channel_distance,
	_camera_channel_field_of_view,
	_camera_channel_orientation,
	k_camera_channel_count
};

/* s_observer_command::channel_flags */
enum
{
	k_camera_channel_has_own_timer_flag = 1 << 0,
	k_camera_channel_cuts_flag = 1 << 1
};

/* The view that a camera asks for: it looks along forward at the position from a distance. timer is the blend
   time in seconds. */
struct s_observer_command
{
	dword flags;
	point3f position;
	vector3f offset;
	real screen_shift_x;
	real screen_shift_y;
	real distance;
	real field_of_view;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	transform4x3f object_matrix;
	long object_index;
	real timer;
	byte channel_flags[8];
	real channel_timers[k_camera_channel_count];
};
CHECK_SIZE(s_observer_command, 0xac);
CHECK_OFFSET(s_observer_command, distance, 0x24);
CHECK_OFFSET(s_observer_command, velocity, 0x44);
CHECK_OFFSET(s_observer_command, object_index, 0x84);
CHECK_OFFSET(s_observer_command, timer, 0x88);
CHECK_OFFSET(s_observer_command, channel_timers, 0x94);

#endif
