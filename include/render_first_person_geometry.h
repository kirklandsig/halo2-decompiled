/* Builds the visible geometry list for a camera. */

#ifndef RENDER_FIRST_PERSON_GEOMETRY_H
#define RENDER_FIRST_PERSON_GEOMETRY_H

#include "base_definitions.h"

struct s_planar_camera_source;

/* Builds the visible geometry list and adds the viewer's unit if the search missed it and the list has
   room before its last slot. */
void __fastcall visibility_build_for_camera(
	s_planar_camera_source const *source, byte const *view, long object_index, long identifier);

/* Applies each cached light to first-person geometry without shadows. The walk up to the light's root
   object has no effect. The result is always true. */
bool __fastcall first_person_geometry_draw_lights(long mode);

/* Queues the visible first-person geometry and draws its passes, or only render mode 16 with single_pass
   set. A view calls it twice, before and after the lights. mode is the depth layer, as in
   first_person_geometry_queue_lit. */
bool __fastcall first_person_geometry_draw(long mode, bool single_pass);

#endif
