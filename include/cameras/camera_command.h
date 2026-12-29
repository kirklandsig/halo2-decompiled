/* The input that a local camera reads each frame (s_camera_update_input) and the command that it gives in return
   (s_observer_command). The command tells the camera observer (camera_observer_motion.h) where the view should go.
   The observer moves the view there over the time that the command gives. This move is called the blend. */

#ifndef CAMERA_COMMAND_H
#define CAMERA_COMMAND_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* What a command asks of the observer (s_observer_command::flags). Without a reset, time left from the old blend
   replaces a shorter new duration, but only up to two seconds of it. A reset discards that time and keeps the new
   duration, which can be positive. A reset flag here or in channel_flags also clears the channel velocity when a
   view reaches the end of its blend. */
enum e_camera_command_flags
{
	_camera_command_sets_view_bit = 0, /* Without this bit the observer keeps its previous target. */
	_camera_command_resets_blend_bit = 3, /* Discard the old blend time for channels using the common timer. */
	_camera_command_ignores_walls_bit = 4,
	_camera_command_holds_blend_bit = 5, /* Leaves the blended view and its countdowns where they are. */
	_camera_command_uses_object_matrix_bit = 6, /* position and axes are relative to object_matrix */
	k_camera_command_sets_view_flag = 1 << _camera_command_sets_view_bit,
	k_camera_command_resets_blend_flag = 1 << _camera_command_resets_blend_bit,
	k_camera_command_ignores_walls_flag = 1 << _camera_command_ignores_walls_bit,
	k_camera_command_holds_blend_flag = 1 << _camera_command_holds_blend_bit,
	k_camera_command_uses_object_matrix_flag = 1 << _camera_command_uses_object_matrix_bit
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
	k_camera_channel_resets_blend_flag = 1 << 1, /* Discard the old blend time when using this channel's own timer. */
	k_camera_channel_flag_bytes = 8 /* one per channel followed by two spare bytes */
};

/* Input for one local camera update. camera_modes_update fills in the player index and elapsed
   seconds and leaves the movement and look controls at zero. */
struct s_camera_update_input
{
	long local_player_index;
	byte is_active; /* True if the look input counts. It then turns the following, free or orbit camera, and overrides
	                   scripting in the camera director. camera_modes_update leaves this at zero. */
	byte unknown05[3];
	real elapsed_seconds;
	real yaw; /* Changes in yaw, pitch and roll are in radians. */
	real pitch;
	real roll;
	real move_forward; /* The free camera scales all three steps by its speed. */
	real move_left;
	real move_up;
	real zoom; /* Positive input brings the orbit camera closer. */
	byte unknown28[4];
};
CHECK_SIZE(s_camera_update_input, 0x2c);

/* The observer adds the offset to the target position, then steps back along the line of sight.
   Each local camera keeps its last command in s_camera_mode_state. */
struct s_observer_command
{
	dword flags;
	point3f position;
	vector3f offset; /* Forward and right in the horizontal plane, then up. */
	real screen_shift_x; /* Both shifts are fractions of half the view height. */
	real screen_shift_y;
	real distance; /* World units back from the target. */
	real field_of_view; /* Radians. */
	vector3f forward;
	vector3f up;
	vector3f velocity; /* World units per second. */
	transform4x3f object_matrix;
	long object_index; /* Identifies the object when uses_object_matrix is set. Ignored otherwise. */
	real timer; /* Blend time in seconds unless the channel has its own timer. */
	byte channel_flags[k_camera_channel_flag_bytes];
	real channel_timers[k_camera_channel_count]; /* Seconds. */
};
CHECK_SIZE(s_observer_command, 0xac);
CHECK_OFFSET(s_observer_command, distance, 0x24);
CHECK_OFFSET(s_observer_command, velocity, 0x44);
CHECK_OFFSET(s_observer_command, object_index, 0x84);
CHECK_OFFSET(s_observer_command, timer, 0x88);
CHECK_OFFSET(s_observer_command, channel_timers, 0x94);

#endif
