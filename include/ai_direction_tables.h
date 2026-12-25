/* Tables of sample directions around a forward axis (i), each with an offset to the side (j and k). */

#ifndef AI_DIRECTION_TABLES_H
#define AI_DIRECTION_TABLES_H

/* Fills the tables: nine directions within the forward cone, then two rings of eight around it. The
   offsets of the forward samples reach 0.7 to the side. */
void __fastcall ai_initialize_direction_tables(void);

#endif
