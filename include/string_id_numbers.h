/* The string ids of the numbers 0 to 100. */

#ifndef STRING_ID_NUMBERS_H
#define STRING_ID_NUMBERS_H

/* Returns the string id of a number from 0 to 100, or 0 out of range. The ids go from 0x30a to 0x36e, with
   the number of digits (1, 2 or 3) in the top byte. */
long __fastcall string_get_text_handle(long index);

#endif
