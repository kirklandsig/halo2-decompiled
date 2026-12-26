/* Names a numbered text, such as a team's name or a random player name, by the string ID of its number. */

#ifndef STRING_ID_NUMBERS_H
#define STRING_ID_NUMBERS_H

/* Returns the string ID of the number index written in digits, from 0 to 100, or _string_id_none outside
   that range. */
long __fastcall string_get_number_handle(long index);

#endif
