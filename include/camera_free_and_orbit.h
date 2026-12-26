/* The two cameras of the camera director (camera_director_and_spectator.cpp): one flies freely, the other orbits
   the point that the player looks from. */

#ifndef CAMERA_FREE_AND_ORBIT_H
#define CAMERA_FREE_AND_ORBIT_H

#include "base_definitions.h"
#include "real_math_types.h"

/* The free camera stores its position. The orbit camera uses the same space for its distance
   from the player, in place of position.y. Both keep yaw and pitch in radians. */
struct s_camera_view_point
{
	union
	{
		point3f position;
		struct
		{
			real unused_x;
			real distance; /* Orbit radius in world units. */
			real unused_z;
		};
	};
	real yaw;
	real pitch;
};

/* The director keeps these angles in radians alongside the free position or orbit distance. */
struct s_camera_director_state : s_camera_view_point
{
	real roll;
	real field_of_view;
};

/* Points to the position at the start of the first local user's director state, or NULL before setup. */
extern point3f *g_camera_director_primary_state;

/* Both update routines keep their camera in the s_camera_director_state at state, read the s_camera_update_input
   at input and write the s_observer_command at output (camera_command.h). */

/* Orbits the player's eye or, for some driving seats, the vehicle's center of mass. Zoom changes
   the distance even without active look input, down to 0.6 world units. Active look input blocks
   player control and limits pitch to 72 degrees up or down. Only sets a view if the player has a unit. */
void __stdcall camera_orbit_on_update(void *state, void *input, void *output);

/* Flies along the horizontal heading and moves vertically with move_up. Active look input limits
   pitch to just short of vertical. An attached camera moves with its reference object. */
void __stdcall camera_free_on_update(void *state, void *input, void *output);

/* Attaches the free camera to an object, or detaches it with NONE. Uses local user zero's camera
   position to keep the view in place. Before that camera is set up, only the object index changes. */
void __fastcall camera_free_set_reference_object(long object_index);

#endif
