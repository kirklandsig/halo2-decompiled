/* The director can fly freely or orbit the player's viewpoint. */

#ifndef CAMERA_FREE_AND_ORBIT_H
#define CAMERA_FREE_AND_ORBIT_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Where a camera is and which way it faces, with the angles in radians. The orbit camera, which has no place of its
   own, keeps its distance from the player there. */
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

/* Orbits the player's viewpoint at a distance of at least 0.6 world units. Active look input blocks
   player control. Only sets a view when the player has a unit. */
void __stdcall camera_orbit_on_update(void *state, void *input, void *output);

/* Flies along the horizontal heading and moves vertically with move_up. Active look input limits
   pitch to just short of vertical. An attached camera moves with its reference object. */
void __stdcall camera_free_on_update(void *state, void *input, void *output);

/* Attaches the free camera to an object, or detaches it with NONE. The camera's present position is stored
   in the space of the object, so the view stays where it is. */
void __fastcall camera_free_set_reference_object(long object_index);

#endif
