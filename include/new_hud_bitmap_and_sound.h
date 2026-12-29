/* Finds the image of a HUD bitmap widget, and starts and stops the HUD's warning sounds.
   The player's HUD style selects among the images and the sounds. */

#ifndef NEW_HUD_BITMAP_AND_SOUND_H
#define NEW_HUD_BITMAP_AND_SOUND_H

#include "base_definitions.h"

struct s_new_hud_bitmap_widget;
struct box2f;
struct s_interface_sound_block;

/* Writes the bitmap index, bitmap size in pixels and sprite bounds in texture coordinates.
   The alternate style takes the second image when available. Without a shader or image, only the
   index is set to NONE. */
void __fastcall new_hud_get_widget_bitmap(
	long local_player_index, s_new_hud_bitmap_widget const *widget, long *bitmap_index, long *width,
	long *height, box2f *bounds);

/* Each entry in block lists a warning sound for each HUD style and the flags that trigger it.
   The player's style selects the sound. Any trigger in active_flags requests playback.
   See e_hud_warning_sound_flags in new_hud_state_and_layouts.cpp.
   Between calls, keep each entry's sound index or NONE in sounds and one bit per entry in playing.
   Any matching trigger sets the playing bit, even if playback fails. A loop starts only
   without a sound index. A simple sound also restarts if its playing bit was clear.
   When the trigger clears, an entry with an index drops it, clears the bit and asks any loop to stop.
   A simple sound can finish on its own. */
void __fastcall new_hud_apply_sound_flags(
	long local_player_index, dword active_flags, s_interface_sound_block const *block, long *sounds,
	word *playing);

#endif
