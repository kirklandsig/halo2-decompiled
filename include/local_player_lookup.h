/* Camera, sound and HUD code use these lookups to find the player assigned to a local user.
   Both take a local user slot from 0 to 3 or NONE for a missing slot. */

#ifndef LOCAL_PLAYER_LOOKUP_H
#define LOCAL_PLAYER_LOOKUP_H

/* True when the local slot has a player. NONE means no slot. */
bool __fastcall local_player_is_active(long local_player_index);

/* Returns the index of the player assigned to the local user slot.
   A missing slot and an unassigned slot both give NONE. */
long __fastcall player_get_index(long local_player_index);

#endif
