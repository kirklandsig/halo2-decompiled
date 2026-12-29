/* Requests the image of a HUD bitmap widget and tells whether it is ready to draw. */

#ifndef NEW_HUD_BITMAP_LOADING_H
#define NEW_HUD_BITMAP_LOADING_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;

/* Returns true if the widget needs no texture or the requested texture is available.
   Requests the texture for this layout and player style. A pending or failed request returns false.
   local_player_index selects the player's HUD style. unused_status has no effect.
   A missing shader or image leaves the widget ready. */
bool __fastcall new_hud_bitmap_is_ready(
	long local_player_index, byte const *unused_status, s_new_hud_bitmap_widget const *widget);

#endif
