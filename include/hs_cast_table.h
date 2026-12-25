/* Script expressions and function returns share a table of type conversions. */

#ifndef HS_CAST_TABLE_H
#define HS_CAST_TABLE_H

/* The table starts empty. These entries handle void, boolean and numeric results, plus object lists in row
   31. That row accepts AI references (19), objects (50 through 55) and names (56 through 61). */
void __fastcall hs_cast_table_initialize(void);

#endif
