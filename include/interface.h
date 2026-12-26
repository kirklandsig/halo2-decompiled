/* The interface sets up the HUD, first-person weapons and mission objectives. The globals tag
   supplies shared assets such as the motion sensor bitmaps. */

#ifndef INTERFACE_H
#define INTERFACE_H

/* Allocates game state for the HUD, first-person weapons and objectives. */
void interface_start_parts(void);

/* Each new map starts with all five objectives hidden and the default text colors restored. */
void interface_initialize_for_new_map(void);

/* Detaches all first-person users. */
void interface_dispose_from_old_map(void);

/* asset_kind selects a tag reference within the first entry of the interface block. Returns its
   tag index. The entry and slot must exist. */
long __fastcall interface_globals_tag_at(short asset_kind);

#endif
