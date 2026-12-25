/* Works out the whole fog of a view: calls the steps in their order and then decides what stands behind
   the fog and how far one can see. */

#ifndef FOG_VIEW_STATE_H
#define FOG_VIEW_STATE_H

#include "base_definitions.h"

union point3f;
union vector3f;

/* Writes the view's fog to output as an s_view_fog_state. */
void __fastcall fog_state_compute_for_view(
	long cluster_index, byte *output, point3f const *position, vector3f const *view_direction, byte has_sky,
	bool enabled);

#endif
