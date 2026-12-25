/* Finds the object that a simulation entity stands for. */

#ifndef SIMULATION_ENTITY_OBJECT_H
#define SIMULATION_ENTITY_OBJECT_H

/* Returns NONE if the identifier is NONE or differs from the one in the slot, if the entity has no object,
   or if its definition says that it has no live object (v7). */
long __fastcall simulation_entity_get_object(long entity_index);

#endif
