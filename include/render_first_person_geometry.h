/* Finds the geometry visible to the camera and draws first-person models, lights and fog. */

#ifndef RENDER_FIRST_PERSON_GEOMETRY_H
#define RENDER_FIRST_PERSON_GEOMETRY_H

#include "base_definitions.h"

struct s_planar_camera_source;

/* Searches for visible geometry using the supplied camera and projection.
   Uses the current view's cluster and ignores cluster_index. object_index is the viewer's unit or NONE.
   Adds that unit if the search missed it and there is room before the list's last slot. */
void __fastcall visibility_build_for_camera(
	s_planar_camera_source const *camera_source, byte const *projection, long object_index, long cluster_index);

/* Lights first-person geometry without shadows. Skips cached lights with no first-person geometry.
   mode (e_depth_layer_mode) selects the near layer, the far layer or both. Always returns true. */
bool __fastcall first_person_geometry_draw_lights(long mode);

/* Queues the visible first-person parts and particles of the depth layer (e_depth_layer_mode) and draws
   their passes. A second call after the lights, with only_fog set, draws only their fog. Always returns
   true. */
bool __fastcall first_person_geometry_draw(long mode, bool only_fog);

#endif
