/* The camera mode of each local player: the update routine that moves the camera, its state, the running
   transition and the last command for the camera observer. camera_modes.cpp works on them. */
#ifndef CAMERA_MODES_H
#define CAMERA_MODES_H
#include "base_definitions.h"
#include "layout_checks.h"
#include "local_players.h"

/* Parts of s_camera_mode_state that lie inside the update routine's own state or behind it. While the first is
   set the player's look input has no effect, and while the second is set player_control_build_action drops all
   input but the confirm button. The others are the last s_observer_command and four s_camera_axis_state. */
enum
{
	k_camera_mode_blocks_look_offset = 0x55,
	k_camera_mode_blocks_input_offset = 0x56,
	k_camera_mode_command_offset = 0x5c,
	k_camera_mode_axes_offset = 0x110
};

/* Who moves the cameras (s_camera_mode_globals::mode). */
enum e_camera_control_mode
{
	_camera_control_player = 0,
	_camera_control_player_1,
	_camera_control_director,
	_camera_control_unchanged,    /* the present update routines go on */
	_camera_control_first_person  /* first person view, on a reset only */
};

/* What a player's unit does in a seat (s_camera_mode_state::seat_phase). Getting in and out count only for seats with a
   camera of their own for it. */
enum e_camera_seat_phase
{
	_camera_seat_phase_none = 0,
	_camera_seat_phase_getting_in,
	_camera_seat_phase_seated,
	_camera_seat_phase_getting_out
};

/* mode_state_data is the first field of the update routine's own state, which each routine lays out in its
   way. */
struct s_camera_mode_state
{
	byte initialized[4];
	real transition_time_remaining; /* seconds left of the transition to this camera */
	byte unknown08[4];
	void *proc; /* the update routine */
	real mode_state_data;
	real second_state_word;
	byte unknown18[0x55 - 0x18];
	byte blocks_look;
	byte blocks_input;
	byte unknown57;
	word seat_phase;
	byte unknown5a[0x108 - 0x5a];
	/* set with each new routine; nothing reads them */
	byte flag108;
	byte unknown109[3];
	real value10c;
	byte unknown110[0x140 - 0x110];
};

struct s_camera_mode_globals
{
	union
	{
		dword data[0x143];
		struct
		{
			real elapsed_seconds;
			long mode;	/* an e_camera_control_mode */
			bool reset_pending;
			byte unknown9[3];
			s_camera_mode_state entries[k_local_player_limit];
		};
	};
};
extern s_camera_mode_globals g_camera_modes;
CHECK_SIZE(s_camera_mode_state, 0x140);
CHECK_OFFSET(s_camera_mode_state, blocks_look, k_camera_mode_blocks_look_offset);
CHECK_OFFSET(s_camera_mode_state, blocks_input, k_camera_mode_blocks_input_offset);
CHECK_SIZE(s_camera_mode_globals, 0x50c);

union point3f;
union vector3f;

/* Puts a local player back into first person view and forgets the seat phase. Does nothing unless the
   players move their cameras. */
void __fastcall camera_reset_player_view(long index);

bool __fastcall camera_is_observer(long index);

enum e_camera_view_type
{
	_camera_view_first_person = 0,
	_camera_view_following,
	_camera_view_scripted,
	_camera_view_other
};

/* Returns the kind of view of a local player. A first person view counts as another kind until the transition
   to it is over. */
long __fastcall camera_get_view_type(long index);

/* Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
   The second byte of the scripted camera's state marks a new command. */
void __stdcall camera_scripting_set_enabled(byte value);

/* Lets the local player watch the unit fall to its death. The spectator tries to switch targets after two
   seconds, even in multiplayer. */
void __fastcall camera_start_fall_observer(long unit_index);

/* Sets up each local player's camera and input axes and clears the scripted camera's mode and object. Each
   camera starts in first person. */
void camera_modes_reset(void);

/* Submits a command for each assigned local player. Only the first assigned slot sees a pending reset or
   runs the scripted callback directly. A camera that sets no view leaves the last command
   without its flag for a view. */
void __fastcall camera_modes_update(real elapsed);

/* Gets where the camera of a unit is and which way it looks, for the view that suits the unit. Returns
   that view as camera_choose_unit_view does. */
short __fastcall camera_compute_pose(long unit_index, point3f *position, vector3f *forward);

extern byte g_camera_director_scripting_enabled;

#endif
