/* Tells whether a weapon's magazine is busy reloading or chambering a round. A magazine stays busy through the
   pauses between reload stages and while waiting to chamber a round. */

#ifndef WEAPON_MAGAZINE_BUSY_H
#define WEAPON_MAGAZINE_BUSY_H

/* Returns true if the selected magazine is busy reloading or chambering a round.
   NONE tests all magazines and returns true if any is busy. An absent magazine returns false. */
bool __fastcall weapon_magazine_is_busy(long object_index, long magazine_index);

#endif
