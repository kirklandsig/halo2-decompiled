/* String IDs for the numbers 0 to 100 written in digits. Lists of team names and random player
   names use these IDs to look up entries by number. */

#ifndef STRING_ID_NUMBERS_H
#define STRING_ID_NUMBERS_H

/* Returns the string ID of the number index written in digits, from 0 to 100, or _string_id_none outside
   that range. */
long __fastcall string_get_number_handle(long index);

#endif
