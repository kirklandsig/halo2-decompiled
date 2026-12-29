/* Game state for the weapons each local player sees in first person. */

#ifndef FIRST_PERSON_MEMORY_H
#define FIRST_PERSON_MEMORY_H

/* Reserves one record per user and a pair of poses per weapon slot. The current pose comes first,
   followed by the pose saved for blending. */
void __fastcall first_person_weapons_allocate(void);

#endif
