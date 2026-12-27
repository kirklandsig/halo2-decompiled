/* Chooses and runs the cameras of the local players. One control mode for all of them says who moves the cameras,
   and the game only ever sets _camera_control_player. Each local player has an update routine, its state and its last
   command to the camera observer, which moves the view. The routine changes as the player enters a vehicle or dies,
   and when a script takes over all the cameras. camera_compute_pose also gives a unit's camera position
   and direction without changing any local camera. */

#ifndef CAMERA_MODES_H
#define CAMERA_MODES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "local_players.h"
#include "camera_command.h"
#include "unit_cameras.h"
#include "camera_free_and_orbit.h"
#include "camera_director_and_spectator.h"

/* Who moves the cameras (s_camera_mode_globals::mode). */
enum e_camera_control_mode
{
	_camera_control_player = 0,
	_camera_control_player_without_view_reset,    /* Same updates as player, but camera_reset_player_view ignores this mode. */
	_camera_control_director,
	_camera_control_unchanged,    /* the present update routines go on */
	_camera_control_first_person  /* first person view, on a reset only */
};

/* The unit's seat phase. Only seats with a transition camera report getting in or out.
   Other seats count as seated throughout the entry and exit animations. */
enum e_camera_seat_phase
{
	_camera_seat_phase_none = 0,
	_camera_seat_phase_getting_in,
	_camera_seat_phase_seated,
	_camera_seat_phase_getting_out
};

/* What a local player's camera shows (camera_get_view_type). */
enum e_camera_view_type
{
	_camera_view_first_person = 0,
	_camera_view_following,
	_camera_view_scripted,
	_camera_view_other
};

/* The views from the player's own unit, one bit for each kind. */
enum { k_camera_own_unit_view_mask = (1 << _camera_view_first_person) | (1 << _camera_view_following) };

enum { k_camera_axis_count = 4, k_camera_mode_header_words = 3 }; /* Time, mode and reset flag. */

/* Reset copies the defaults for each local camera's axes. Nothing reads them afterwards. */
struct s_camera_axis_state
{
	dword initial_value; /* The bits of a real, copied as a dword. */
	real current;
	real target;
};

/* Each local slot keeps the active camera state and its last command for the observer. */
struct s_camera_mode_state
{
	byte initialized[4]; /* Reset sets the first byte. */
	real transition_time_remaining; /* seconds left of the transition to this camera */
	byte unknown08[4];
	void *proc; /* the update routine */
	/* The callback in proc determines which state occupies these 64 bytes. */
	union
	{
		struct
		{
			real previous_field_of_view; /* radians, compared against the new zoom angle */
			real second_state_word; /* Cleared on entry. No use is known. */
		} first_person;
		s_camera_follow_mode_state follow;
		s_camera_director_state director;
		s_camera_spectator_state spectator;
		byte storage[0x40];
	} state;
	long unknown50;
	byte unknown54;
	byte blocks_look;  /* The game skips applying yaw and pitch changes. Pitch input still affects recentering. */
	byte blocks_input; /* player_control_build_action drops all input but the confirm button */
	byte unknown57;
	word seat_phase; /* an e_camera_seat_phase */
	byte unknown5a[2];
	s_observer_command command;
	/* set with each new routine; nothing reads them */
	byte unused108;
	byte unknown109[3];
	real unused10c;
	s_camera_axis_state axes[k_camera_axis_count];
};

/* The frame update shares the elapsed time across all local cameras. The first assigned camera
   consumes reset_pending. Startup clears the whole table through data. */
struct s_camera_mode_globals
{
	union
	{
		dword data[k_camera_mode_header_words +
			k_local_player_limit * sizeof(s_camera_mode_state) / sizeof(dword)];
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
CHECK_SIZE(s_camera_mode_state, 0x140);
CHECK_OFFSET(s_camera_mode_state, state, 0x10);
CHECK_OFFSET(s_camera_mode_state, unknown50, 0x50);
CHECK_OFFSET(s_camera_mode_state, blocks_look, 0x55);
CHECK_OFFSET(s_camera_mode_state, blocks_input, 0x56);
CHECK_OFFSET(s_camera_mode_state, seat_phase, 0x58);
CHECK_OFFSET(s_camera_mode_state, command, 0x5c);
CHECK_OFFSET(s_camera_mode_state, axes, 0x110);
CHECK_SIZE(s_camera_mode_globals, 0x50c);

extern s_camera_mode_globals g_camera_modes;
extern byte g_camera_director_scripting_enabled;

/* Returns the local player to first person and clears the seat phase.
   Only _camera_control_player allows this reset. */
void __fastcall camera_reset_player_view(long local_index);

/* Returns true if this local player uses the spectator camera.
   The camera observer receives commands from every kind of camera. */
bool __fastcall camera_is_spectator(long local_index);

/* Returns an e_camera_view_type. A transition to first person returns _camera_view_other until it ends.
   The spectator and the director without scripting also return _camera_view_other. */
long __fastcall camera_get_view_type(long local_index);

/* Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
   Both changes mark a new command for the director. */
void __stdcall camera_scripting_set_enabled(byte is_enabled);

/* Lets the unit's controlling player watch it fall if that player is local.
   Sets the spectator's target timer to two seconds, even in multiplayer. The target can
   change sooner. Pausing stops the automatic switch when the timer runs out. */
void __fastcall camera_start_fall_observer(long unit_index);

/* Sets up each local player's camera and input axes and clears the scripted camera's mode and object. Each
   camera starts in first person. */
void camera_modes_reset(void);

/* Advances each assigned camera by elapsed seconds of unscaled frame time. Only the first assigned slot
   runs the scripted callback directly. A camera that supplies no view resends its last command with
   the sets_view flag cleared. */
void __fastcall camera_modes_update(real elapsed);

/* Writes the unit's camera position and forward direction. Returns _camera_view_first_person or
   _camera_view_following according to the unit's seat. */
short __fastcall camera_compute_pose(long unit_index, point3f *position, vector3f *forward);

#endif
