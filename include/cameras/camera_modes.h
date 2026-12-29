/* Chooses and runs the local players' cameras. One control mode says who moves all the cameras.
   The game only sets _camera_control_player. Each slot keeps its update routine, state and last
   command to the observer, which moves the view. Seat changes, loss of a unit and scripts can
   switch routines. camera_compute_pose gives a unit's camera position and direction without
   moving a local camera. */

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

/* Whether a unit is getting into a seat, sitting in it or getting out. Any parent counts as seated.
   Only a unit's seat with the flag uses_transition_camera reports getting in or out. */
enum e_camera_seat_phase
{
	_camera_seat_phase_none = 0,
	_camera_seat_phase_getting_in,
	_camera_seat_phase_seated,
	_camera_seat_phase_getting_out
};

/* The kind of view a local player's camera gives, as reported by camera_get_view_type. It is separate from
   the control mode above. The visible view can lag behind. */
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

/* One input axis of a local camera. camera_modes_reset copies the default initial value and sets current
   and target to zero. Nothing reads them afterwards. */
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
	real transition_time_remaining; /* Seconds left of the blend to a newly chosen camera. They can carry over to the next camera. */
	byte unknown08[4];
	void *proc; /* the update routine */
	/* proc selects the state member. The scripted camera leaves it untouched. */
	union
	{
		struct
		{
			real previous_field_of_view; /* A change in the scaled and clamped angle in radians requests a separate blend. */
			real unused04; /* Cleared on entry. Nothing reads it. */
		} first_person;
		s_camera_follow_mode_state follow;
		s_camera_director_state director;
		s_camera_spectator_state spectator;
		byte storage[0x40];
	} state;
	long unused50; /* camera_modes_reset clears this and unused54. Nothing reads either. */
	byte unused54;
	byte blocks_look;  /* The game skips applying yaw and pitch changes. Pitch input still affects recentering. */
	byte blocks_input; /* player_control_build_action drops all input but the confirm button */
	byte unknown57;
	word seat_phase; /* an e_camera_seat_phase */
	byte unknown5a[2];
	s_observer_command command;
	/* Set on each routine change. Nothing reads either field. */
	byte unused108;
	byte unknown109[3];
	real unused10c;
	s_camera_axis_state axes[k_camera_axis_count];
};

/* The cameras of all local players and the control mode they share. The frame update shares the elapsed time
   across all of them. The first assigned camera consumes reset_pending, but nothing in the game sets it.
   Startup, camera_modes_reset and leaving a map clear the whole table through data. */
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
CHECK_OFFSET(s_camera_mode_state, unused50, 0x50);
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

/* Returns the installed routine's e_camera_view_type. A transition to first person,
   the spectator and a director without scripting return _camera_view_other.
   A director with scripting enabled returns _camera_view_scripted. */
long __fastcall camera_get_view_type(long local_index);

/* Gives all local cameras to the script or restores each unit's view.
   Both choices set has_new_command and leave the director's scripting flag alone. */
void __stdcall camera_scripting_set_enabled(byte is_enabled);

/* Gives the local player who controls the unit the spectator camera, to watch the unit fall to its death.
   Does nothing if no local player controls it. The level structure must be loaded.
   The first target timer lasts two seconds even in multiplayer. The target can change
   sooner. A pause prevents an automatic switch when time runs out. */
void __fastcall camera_start_fall_spectator(long unit_index);

/* Sets up each local player's camera and input axes and clears the scripted camera's mode and object. Each
   camera starts in first person. */
void camera_modes_reset(void);

/* Advances each assigned camera by elapsed seconds of unscaled frame time and submits its command.
   Only the first assigned slot runs the scripted camera's routine. Without a new view,
   a slot keeps its transition timer and resends its last command with sets_view cleared. */
void __fastcall camera_modes_update(real elapsed);

/* Writes the unit's camera position and forward direction for aim assistance.
   Returns _camera_view_first_person or _camera_view_following according to seat and phase.
   Pass a valid unit. Following requires at least four track keys in increasing pitch order. */
short __fastcall camera_compute_pose(long unit_index, point3f *position, vector3f *forward);

#endif
