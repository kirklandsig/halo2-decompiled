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

union point3f;
union vector3f;

/* Puts a local player back into first person view and forgets the seat phase. Does nothing unless the
   camera mode is 0. */
void __fastcall camera_reset_player_view(long index);

bool __fastcall camera_is_observer(long index);

/* Returns the kind of view of a local player: 0 first person, 1 following, 2 scripted, 3 any other. A
   first person view counts as 3 until the transition to it is over. */
long __fastcall camera_get_view_type(long index);

/* Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
   The second byte of the scripted camera's state marks a new command. */
void __stdcall camera_scripting_set_enabled(byte value);

/* Lets the local player watch the unit fall to its death. The spectator tries to switch targets after two
   seconds, even in multiplayer. */
void __fastcall camera_start_fall_observer(long unit_index);

/* Sets up each local player's camera and input axes and clears the scripted camera's mode and object. The
   mode is 0 here, so each camera starts in first person and the other cases never run. */
void camera_modes_reset(void);

/* Submits a command for each assigned local player. Only the first assigned slot sees a pending reset or
   runs the scripted callback directly. A camera that sets no view leaves the last command with bit 0
   cleared. */
void __fastcall camera_modes_update(real elapsed);

/* Gets where the camera of a unit is and which way it looks, for the view that suits the unit. Returns
   that view as camera_choose_unit_view does. */
short __fastcall camera_compute_pose(long unit_index, point3f *position, vector3f *forward);

extern byte g_camera_director_scripting_enabled;

#endif
