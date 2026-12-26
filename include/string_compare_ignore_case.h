/* Comparing strings without regard to case. */

#ifndef STRING_COMPARE_IGNORE_CASE_H
#define STRING_COMPARE_IGNORE_CASE_H

/* Return -1 if first sorts before second, 0 if they compare equal or 1 if first sorts after second. */
int __fastcall string_compare_ignore_case(char const *first, char const *second);

#endif
