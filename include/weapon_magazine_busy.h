/* Tells whether a weapon is busy with its magazines. */

#ifndef WEAPON_MAGAZINE_BUSY_H
#define WEAPON_MAGAZINE_BUSY_H

/* Tells whether a magazine, or any of them for -1, is reloading or chambering. */
bool __fastcall weapon_magazine_is_busy(long object_index, long slot_index);

#endif
