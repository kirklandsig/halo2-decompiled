/* Asks for the texture of a hud bitmap widget before it is drawn. */

#ifndef NEW_HUD_BITMAP_LOADING_H
#define NEW_HUD_BITMAP_LOADING_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;

/* Requests the texture a bitmap widget shows in the current layout size and player style; false only when
   that texture is not loaded yet. `index` comes in as the local player and is used again for the
   bitmap. */
bool __fastcall new_hud_bitmap_is_ready(long index, byte const *unused, s_new_hud_bitmap_widget const *widget);

#endif
