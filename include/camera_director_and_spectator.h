/* Describes the director and spectator cameras. The director flies freely or follows a script.
   It also has an orbit mode that the game never selects. The spectator watches a fatal fall
   or follows a target after the local player dies. */

#ifndef CAMERA_DIRECTOR_AND_SPECTATOR_H
#define CAMERA_DIRECTOR_AND_SPECTATOR_H

#include "base_definitions.h"
#include "real_math_types.h"

struct s_camera_director_state;
struct s_observer_command;

/* A local camera keeps this in its mode state. Once the fall timer runs out, the spectator looks at
   the falling unit from the last camera position. */
struct s_camera_spectator_state
{
	point3f position; /* where it looks when there is nothing to watch */
	point3f fall_position; /* Once the fall timer runs out, each update with a biped saves the previous camera position here. */
	real yaw; /* Yaw, pitch and field of view are in radians. */
	real pitch;
	real distance; /* Desired distance from the target in world units. */
	real field_of_view;
	real blend_seconds;  /* left of the move to a new target */
	long player_index;   /* who watches */
	long target_player_index; /* Starts with the watcher. A failed search keeps the previous index. */
	long target_object_index; /* A unit, scenery or NONE. */
	real target_seconds; /* left until the next target */
	byte fall_updates; /* Camera updates since the fatal fall or kill volume flag first appears.
	                      The limit is the number of game ticks in 0.33 seconds. */
	char local_index;
};

/* The free camera cuts straight to the new view for this many updates. */
extern byte g_camera_free_snap_frames_remaining;

/* Starts the director at the place where it was last or, the first time, at the first start location of
   the scenario. */
void __fastcall camera_director_initialize(s_camera_director_state *state, long local_user_index);

/* Builds the director's next camera command from the free camera, the orbit camera or a script.
   state is an s_camera_director_state and input is an s_camera_update_input.
   With scripting enabled and look input inactive, it runs the script and remembers the observer's
   previous view for local user zero. This requires a loaded structure. Active look input during
   scripting copies the remembered position and facing to user zero's director and requests a cut.
   camera_modes_update leaves look input inactive. */
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);

/* Starts the spectator at the local camera and chooses its first target and its viewing angles. Requires a
   local index other than NONE and a loaded structure. The camera aims 27 to 63 degrees down. It starts
   half a unit from the target and moves back to a chosen distance of 2 to 6 units.
   If suppress_auto_advance differs from NONE, neither the timeout nor a press of A changes the target
   until the next search. Losing the target starts a search. So does initialization if the watcher
   has neither a current nor a previous unit. */
void __fastcall camera_spectator_initialize(s_camera_spectator_state *spectator, long local_index,
	long suppress_auto_advance);

/* Builds the spectator's view and decides when to change targets. state is an s_camera_spectator_state and
   input an s_camera_update_input.
   A new target normally gets three seconds, or fifteen in multiplayer. A new press of A can skip
   once the time left is more than a second below that duration. Pausing stops automatic changes
   but the timer still runs. A missing target prompts an immediate search. */
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *output);

#endif
