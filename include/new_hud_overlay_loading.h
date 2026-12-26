/* Texture requests for full-view HUD effects. */

#ifndef NEW_HUD_OVERLAY_LOADING_H
#define NEW_HUD_OVERLAY_LOADING_H

#include "base_definitions.h"

struct s_new_hud_overlay_widget;

/* Requests the overlay's texture for the current layout size and player style. Returns false only
   when the requested texture is unavailable. A missing effect or image leaves the widget ready. */
bool __fastcall new_hud_overlay_is_ready(s_new_hud_overlay_widget const *widget, long local_player_index);

#endif
