/* Draws HUD warnings such as low ammunition in a row 50 pixels below the center anchor. */

#ifndef NEW_HUD_WARNING_ICONS_H
#define NEW_HUD_WARNING_ICONS_H

/* Draws the local player's flashing and fading warning icons in a centered row. Each fades at full size
   before its gap closes. Icons without a shader or image take no space. */
void __fastcall new_hud_warning_icons_draw(long user_index);

#endif
