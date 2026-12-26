/* The camera mode of each local player: the update routine that moves the camera, its state, the running
   transition and the last command for the camera observer. camera_modes.cpp works on them. */
#ifndef CAMERA_MODES_H
#define CAMERA_MODES_H
#include "base_definitions.h"
#include "layout_checks.h"
#include "local_players.h"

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

/* The state of an input axis. Nothing reads it. */
struct s_camera_axis_state
{
	dword initial_value; /* a real, copied as a word */
	real current;
	real target;
};

enum { k_camera_axis_count = 4 };

/* The camera of a local player */
struct s_camera_mode_state
{
	byte initialized[4];
	real transition_time_remaining; /* seconds left of the transition to this camera */
	byte unknown08[4];
	void *proc; /* the update routine */
	/* The update routine's own state, which each routine lays out in its way. These are its first two words. */
	real mode_state_data;
	real second_state_word;
	byte unknown18[0x50 - 0x18];
	long unknown50;
	byte unknown54;
	byte blocks_look;  /* the player's look input has no effect */
	byte blocks_input; /* player_control_build_action drops all input but the confirm button */
	byte unknown57;
	word seat_phase; /* an e_camera_seat_phase */
	byte unknown5a[2];
	byte command[0xac]; /* the last s_observer_command */
	/* set with each new routine; nothing reads them */
	byte unused108;
	byte unknown109[3];
	real unused10c;
	s_camera_axis_state axes[k_camera_axis_count];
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
CHECK_OFFSET(s_camera_mode_state, blocks_look, 0x55);
CHECK_OFFSET(s_camera_mode_state, blocks_input, 0x56);
CHECK_OFFSET(s_camera_mode_state, seat_phase, 0x58);
CHECK_OFFSET(s_camera_mode_state, command, 0x5c);
CHECK_OFFSET(s_camera_mode_state, axes, 0x110);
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

/* The views from the player's own unit, one bit for each kind. */
enum { k_camera_own_unit_view_mask = (1 << _camera_view_first_person) | (1 << _camera_view_following) };

/* Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
   The second byte of the scripted camera's state marks a new command. */
void __stdcall camera_scripting_set_enabled(byte is_enabled);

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
