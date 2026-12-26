/* Finds the geometry visible to the camera and draws first-person models, lights and fog. */

#ifndef RENDER_FIRST_PERSON_GEOMETRY_H
#define RENDER_FIRST_PERSON_GEOMETRY_H

#include "base_definitions.h"

struct s_planar_camera_source;

/* Searches for visible geometry using the camera in source and its projection in view.
   Uses the current view's cluster regardless of identifier. Adds the viewer's unit if object_index
   is not NONE, the search missed it and there is room before the list's last slot. */
void __fastcall visibility_build_for_camera(
	s_planar_camera_source const *source, byte const *view, long object_index, long identifier);

/* Lights first-person geometry in the given depth layer, skipping empty light lists and disabling
   shadows. Always returns true. */
bool __fastcall first_person_geometry_draw_lights(long mode);

/* Queues visible first-person parts and particles for the depth layer. The second call, with
   single_pass set, draws only fog after lighting. Both calls return true. */
bool __fastcall first_person_geometry_draw(long mode, bool single_pass);

#endif
