/* The HUD tests the line of sight to an onscreen marker if any icon definition has different normal and
   alternate sequence indices. */

#ifndef HUD_MARKER_OCCLUSION_CHECK_H
#define HUD_MARKER_OCCLUSION_CHECK_H

struct s_marker_list;

/* An icon with a normal sequence but no alternate still needs the test. A blocked line of sight hides that
   icon. */
bool __fastcall hud_marker_has_occlusion_variant(s_marker_list const *list);

#endif
