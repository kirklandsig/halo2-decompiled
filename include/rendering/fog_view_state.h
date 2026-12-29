/* Combining fog around the camera and choosing the background, sky visibility and far clip. */

#ifndef FOG_VIEW_STATE_H
#define FOG_VIEW_STATE_H

#include "base_definitions.h"

union point3f;
union vector3f;
struct s_fog_state;

/* Works out the fog of a view and writes it to output. With enabled false, no loaded scenario or structure,
   or cluster_index NONE, clears the fog, copies has_sky to output->is_sky_visible and leaves
   the global fog gamma and its weight unchanged. Otherwise updates both globals for this view.
   Opaque flat fog hides the sky. Without sky or plane fog an opaque layer can set the far clip. */
void __fastcall fog_state_compute_for_view(
	long cluster_index, s_fog_state *output, point3f const *position, vector3f const *view_direction, byte has_sky,
	bool enabled);

#endif
