/* The player's HUD style selects the images on the screen and the sounds that accompany warnings. */

#ifndef NEW_HUD_BITMAP_AND_SOUND_H
#define NEW_HUD_BITMAP_AND_SOUND_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;
struct box2f;
struct s_interface_sound_block;

/* Returns the bitmap index, bitmap size in pixels and sprite bounds in texture coordinates.
   The alternate style takes the second image when available. Without a shader or image, only the
   index is set to NONE. */
void __fastcall new_hud_get_widget_bitmap(
	long local_player_index, s_new_hud_bitmap_widget const *widget, long *bitmap_index, long *width,
	long *height, box2f *bounds);

/* An entry matches if any of its trigger flags are set in state. It sets its playing bit even if
   playback fails. The sounds array holds one sound index per entry, or NONE.
   When the trigger clears, an entry with an index drops it, clears the bit and asks any loop to stop. */
void __fastcall new_hud_apply_sound_flags(
	long local_player_index, dword state, s_interface_sound_block const *block, long *sounds,
	word *playing);

#endif
