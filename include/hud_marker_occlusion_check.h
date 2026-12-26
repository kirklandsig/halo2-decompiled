/* The HUD tests the line of sight to an onscreen marker only if one of its icons looks different, or does not
   show, when something is in the way. */

#ifndef HUD_MARKER_OCCLUSION_CHECK_H
#define HUD_MARKER_OCCLUSION_CHECK_H

struct s_marker_list;

/* Return true if any icon with an in-range image index has different blocked and normal
   sequence indices. The comparison includes NONE and does not check the bitmap or shader. */
bool __fastcall hud_marker_has_occlusion_variant(s_marker_list const *list);

#endif
