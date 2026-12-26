/* A magazine stays busy through the pauses between reload stages and while waiting to chamber a round. */

#ifndef WEAPON_MAGAZINE_BUSY_H
#define WEAPON_MAGAZINE_BUSY_H

/* For NONE return true if any magazine is busy. Other indices select one magazine or return false if absent. */
bool __fastcall weapon_magazine_is_busy(long object_index, long magazine_index);

#endif
