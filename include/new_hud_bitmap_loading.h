/* Requesting the image for a HUD bitmap before the view switches to a new layout. */

#ifndef NEW_HUD_BITMAP_LOADING_H
#define NEW_HUD_BITMAP_LOADING_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;

/* Returns true if the widget needs no texture or the requested texture is available.
   Requests the texture for this layout and player style. Only a pending texture returns false.
   Pass the local player index. The function reuses its copy for the bitmap index.
   A missing shader or image leaves the widget ready. */
bool __fastcall new_hud_bitmap_is_ready(
	long player_or_bitmap_index, byte const *unused_status, s_new_hud_bitmap_widget const *widget);

#endif
