/* The local player's model selects the HUD colors, images and warning sounds. */

#ifndef NEW_HUD_PLAYER_STYLE_H
#define NEW_HUD_PLAYER_STYLE_H

/* Returns true when the local player sees the alternate HUD style. Player models 1 and 3 select it.
   They are the same character in the campaign's and in the multiplayer set of models.
   An unassigned local player uses the default style. */
bool __fastcall new_hud_is_alternate_style(long local_player_index);

#endif
