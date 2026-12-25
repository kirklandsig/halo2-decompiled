/* The memory of the first person weapons, which lies in the game state. */

#ifndef FIRST_PERSON_MEMORY_H
#define FIRST_PERSON_MEMORY_H

/* Reserves the first person state of the four local users (0x20cc bytes each) and the buffers for the node
   orientations of their two weapons (0x1000 bytes each). */
void __fastcall first_person_weapons_allocate(void);

#endif
