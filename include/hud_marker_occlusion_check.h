/* The HUD tests the line of sight to an onscreen marker only if one of its icons looks different, or does not
   show, when something is in the way. */

#ifndef HUD_MARKER_OCCLUSION_CHECK_H
#define HUD_MARKER_OCCLUSION_CHECK_H

struct s_marker_list;

/* Return true if a valid icon's blocked sequence differs from its normal sequence.
   A missing blocked sequence counts as a change when the normal sequence exists. */
bool __fastcall hud_marker_has_occlusion_variant(s_marker_list const *list);

#endif
