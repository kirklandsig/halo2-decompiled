/* Script expressions and function returns share a table of type conversions. */

#ifndef HS_CAST_TABLE_H
#define HS_CAST_TABLE_H

/* Install conversions by result row and source column. In addition to void, boolean and numeric
   results, scripts can request an object list from an AI reference, an object or a scenario name. */
void __fastcall hs_cast_table_initialize(void);

#endif
