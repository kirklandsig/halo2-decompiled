/* Chooses the image of a hud bitmap widget, and plays and stops the warning sounds of the hud. */

#ifndef NEW_HUD_BITMAP_AND_SOUND_H
#define NEW_HUD_BITMAP_AND_SOUND_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;
struct box2f;
struct s_interface_sound_block;

/* Gets the image a bitmap widget shows: its index in the bitmap tag, its size in pixels and its part of
   the texture. */
void __fastcall new_hud_get_widget_bitmap(
	long local_player_index, s_new_hud_bitmap_widget const *widget, long *bitmap_index, long *width,
	long *height, box2f *bounds);

/* Any matching flag starts the entry's sound for the player's HUD style. */
void __fastcall new_hud_apply_sound_flags(
	long local_player_index, dword state, s_interface_sound_block const *block, long *sounds,
	word *playing);

#endif
