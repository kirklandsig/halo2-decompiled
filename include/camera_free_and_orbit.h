/* The free camera and the camera that orbits an object. */

#ifndef CAMERA_FREE_AND_ORBIT_H
#define CAMERA_FREE_AND_ORBIT_H

union point3f;

/* Orbits the player's viewpoint at a distance of at least 0.6 units. */
void __stdcall camera_orbit_on_update(void *state, void *input, void *output);

/* Active look input limits pitch to just short of vertical. */
void __stdcall camera_free_on_update(void *state, void *input, void *output);

/* Attaches the free camera to an object, or detaches it with NONE. The camera's present position is stored
   in the space of the object, so the view stays where it is. */
void __fastcall camera_free_set_reference_object(long object_index);

extern point3f *g_camera_director_primary_state;

#endif
