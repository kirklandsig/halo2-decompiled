/* Draws the warning icons of the HUD, such as those for low ammunition, in a row below the view's center. */

#ifndef NEW_HUD_WARNING_ICONS_H
#define NEW_HUD_WARNING_ICONS_H

/* Centers the local player's flashing and fading icons. Each fades at full size before its gap closes.
   Icons without a shader or image take no space. */
void __fastcall new_hud_warning_icons_draw(long user_index);

#endif
