/* The HUD tests the line of sight to an onscreen marker only if an icon's blocked sequence index
   differs from its normal one. */

#ifndef HUD_MARKER_OCCLUSION_CHECK_H
#define HUD_MARKER_OCCLUSION_CHECK_H

struct s_hud_marker;

/* Return true if any icon with an in-range image index has different blocked and normal
   sequence indices. The comparison includes NONE and does not check the bitmap or shader. */
bool __fastcall hud_marker_has_occlusion_variant(s_hud_marker const *marker);

#endif
