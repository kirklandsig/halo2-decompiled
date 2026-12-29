/* The AI samples directions around the forward axis and keeps a sideways offset for each one. */

#ifndef AI_DIRECTION_TABLES_H
#define AI_DIRECTION_TABLES_H

/* Build nine samples within 3 degrees of forward, with offsets up to 0.7 units.
   Two more rings each have eight directions, at 30 and 55 degrees from forward. */
void __fastcall ai_initialize_direction_tables(void);

#endif
