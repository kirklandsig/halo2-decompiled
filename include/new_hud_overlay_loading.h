/* Asks for the texture of a hud overlay widget before it is drawn. */

#ifndef NEW_HUD_OVERLAY_LOADING_H
#define NEW_HUD_OVERLAY_LOADING_H

#include "base_definitions.h"

/* Requests the overlay texture for the current layout size and player style. Returns false only when the
   requested texture is unavailable. A missing effect or image leaves the widget ready. */
bool __fastcall new_hud_overlay_is_ready(byte const *widget_bytes, long local_player_index);

#endif
