/* Numbered text entries, including random player names, use string IDs for the numbers 0 to 100. */

#ifndef STRING_ID_NUMBERS_H
#define STRING_ID_NUMBERS_H

/* Returns the number's string ID, or _string_id_none outside 0 to 100. The low indices run from
   0x30a to 0x36e and the high byte counts decimal digits. */
long __fastcall string_get_text_handle(long index);

#endif
