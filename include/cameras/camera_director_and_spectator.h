/* The director and spectator cameras. The update routine of each builds the command that tells the camera
   observer where to put a local player's view. camera_modes.cpp chooses the routine.
   The game never selects the director, which supports free flight, scripts and orbit.
   The spectator watches a fatal fall or gives a player without a unit a view,
   even before the first multiplayer spawn. */

#ifndef CAMERA_DIRECTOR_AND_SPECTATOR_H
#define CAMERA_DIRECTOR_AND_SPECTATOR_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_camera_director_state;
struct s_observer_command;

/* A local camera's spectator state. Once the fall timer expires, the spectator aims at the falling
   unit from the saved fall position. If the biped disappears, the spectator can still aim from there.
   Finding a new unit resets the fall timer. */
struct s_camera_spectator_state
{
	point3f position; /* where it looks when there is nothing to watch */
	point3f fall_position; /* Once the fall timer runs out, each update with a biped saves the previous camera position here. */
	real yaw; /* Yaw, pitch and field of view are in radians. */
	real pitch;
	real distance; /* Desired distance from the target in world units. */
	real field_of_view;
	real blend_seconds;  /* Measures seconds left in the move to a new target and can go negative. */
	long player_index;   /* who watches */
	long target_player_index; /* Starts with the watcher. A failed search keeps the previous index. */
	long target_object_index; /* A unit, scenery or NONE. */
	real target_seconds; /* Counts down to the next target search unless set to k_real_max. */
	byte fall_updates; /* Counts camera updates with a biped after a fall or kill volume flag, up to 0.33 seconds in game ticks. */
	char local_index;
};

/* The free camera cuts straight to the new view for this many updates. */
extern byte g_camera_free_snap_frames_remaining;

/* Sets up one local user's director state at the last director position and facing, which all users share.
   First use starts at the scenario's first start location or, failing that, the origin.
   User zero's state must stay in place, because g_camera_director_primary_state keeps a pointer to it. */
void __fastcall camera_director_initialize(s_camera_director_state *state, long local_user_index);

/* Builds the director's next camera command.
   state is an s_camera_director_state and input is an s_camera_update_input.
   camera_modes_update leaves look input inactive, so during scripting the script supplies the command.
   User zero's previous view is then saved, which requires a loaded structure.
   Active look input during scripting restores the saved position and facing and requests a cut. */
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);

/* Sets the spectator's initial target and view. Requires a loaded structure and local_index
   other than NONE. The local camera position is the fallback aim point. The ordinary view
   aims 27 to 63 degrees down and blends from half a world unit toward 2 to 6 units.
   Unless suppress_auto_advance is NONE, timeout and A cannot change targets until the next
   search. Losing the target starts a search, as does starting with an assigned player
   who has neither a current nor a previous unit. */
void __fastcall camera_spectator_initialize(s_camera_spectator_state *spectator, long local_index,
	long suppress_auto_advance);

/* Builds the spectator's view and decides when to search for another target.
   state is an s_camera_spectator_state and input is an s_camera_update_input.
   Searches normally come three seconds apart, or fifteen in multiplayer. A new press of A
   can skip once the time left is more than a second below that interval, so it can skip
   a multiplayer fall immediately. Pausing blocks timeouts but the timer runs.
   A missing target prompts an immediate search. A search can keep the same target. */
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output);

#endif
