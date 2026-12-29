/* Texture requests for full-view HUD effects. */

#ifndef NEW_HUD_OVERLAY_LOADING_H
#define NEW_HUD_OVERLAY_LOADING_H

#include "base_definitions.h"

struct s_new_hud_overlay_widget;

/* Returns true if the overlay needs no texture or its requested texture is available.
   Requests the texture for the current layout size and player style.
   A missing effect or image leaves the widget ready. Only an unavailable requested texture returns false. */
bool __fastcall new_hud_overlay_is_ready(s_new_hud_overlay_widget const *widget, long local_player_index);

#endif
