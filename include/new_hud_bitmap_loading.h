/* Requesting the image for a HUD bitmap before the view switches to a new layout. */

#ifndef NEW_HUD_BITMAP_LOADING_H
#define NEW_HUD_BITMAP_LOADING_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;

/* Requests the texture for this layout and player style. Only a pending texture returns false.
   The index starts as the local player and receives the selected bitmap. A missing image is ready. */
bool __fastcall new_hud_bitmap_is_ready(
	long player_or_bitmap_index, byte const *unused_status, s_new_hud_bitmap_widget const *widget);

#endif
