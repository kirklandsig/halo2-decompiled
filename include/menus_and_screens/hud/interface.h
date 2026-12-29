/* The interface sets up the HUD, first-person weapons and mission objectives. The globals tag
   supplies shared assets such as the motion sensor bitmaps. */

#ifndef INTERFACE_H
#define INTERFACE_H

/* Allocates game state for the HUD, first-person weapons and objectives. */
void interface_start_parts(void);

/* Resets the HUD, text style and first-person users for a new map.
   It hides all five objectives and restores the default text colors. */
void interface_initialize_for_new_map(void);

/* Clears the unit from each local user's first-person state. */
void interface_dispose_from_old_map(void);

/* Returns the tag index of the requested interface asset. asset_kind is one of the _interface_tag_ numbers,
   which hud.cpp, hud_prompts_and_item_messages.cpp and radar_blip_rendering.cpp each define for themselves.
   It selects a reference within the first entry of the interface block. The entry and slot must exist. */
long __fastcall interface_globals_tag_at(short asset_kind);

#endif
