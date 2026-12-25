/* Tells the ai that a biped stands on a unit. */

#ifndef AI_UNIT_CONTACT_H
#define AI_UNIT_CONTACT_H

/* Report contact to each unit that has an actor (+0x12c). Each actor can look at the other unit if it has
   a prop reference for it. The driver (+0x248) stands in for a vehicle that has one. */
void __fastcall ai_on_unit_contact(long object_index, long biped_index);

#endif
