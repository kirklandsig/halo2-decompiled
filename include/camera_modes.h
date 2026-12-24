/* The camera mode of each local player: the update routine that moves the camera, its state, the running
   transition and the last command for the camera observer. camera_modes.cpp works on them. */
#ifndef CAMERA_MODES_H
#define CAMERA_MODES_H
#include "base_definitions.h"

/* first_person_fov is the first field of the update routine's own state, which other routines lay out in
   their way. While the byte at +0x55 is set the player's look input has no effect, and while the one at +0x56
   is set player_control_build_action drops all input but the confirm button.
   The last s_observer_command is at +0x5c and the four s_camera_axis_state are at +0x110. */
struct s_camera_mode_state
{
	byte initialized[4];
	real value; /* seconds left of the transition to this camera */
	byte unknown08[4];
	void *proc; /* the update routine */
	real first_person_fov;
	real value14;
	byte unknown18[0x58 - 0x18];
	word seat_phase;
	byte unknown5a[0x108 - 0x5a];
	byte flag108;
	byte unknown109[3];
	real value10c;
	byte unknown110[0x140 - 0x110];
};

/* field_0 holds the seconds of the current update. mode is 0 or 1 for the usual cameras of a player, 2 for
   the camera director and 3 to keep the current callbacks. Mode 4 selects first person on reset only. */
struct s_camera_mode_globals
{
    union
    {
        dword data[0x143];
        struct
        {
            dword field_0;
            long mode;
            bool reset_pending;
            byte field_9[3];
            s_camera_mode_state entries[4];
        };
    };
};
extern s_camera_mode_globals g_camera_modes;
typedef char assert_entry_155760_size[(sizeof(s_camera_mode_state) == 0x140) ? 1 : -1];
typedef char assert_storage_4e8c38_size[(sizeof(s_camera_mode_globals) == 0x50c) ? 1 : -1];

#endif
