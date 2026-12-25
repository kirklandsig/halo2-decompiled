/* Script globals share a pool of eight-byte slots. */

#ifndef HS_GLOBAL_VALUES_H
#define HS_GLOBAL_VALUES_H

/* Bit 15 of the global index selects an external global. Each read refreshes its slot from the engine. */
long __fastcall hs_global_get_value(short global_index);

/* An unbound global reads as zero, an empty string or NONE, depending on its type. */
void __fastcall hs_global_refresh_external(short global_index);

/* A write updates the engine if the global has external storage. */
void __fastcall hs_global_commit_value(short global_index);

#endif
