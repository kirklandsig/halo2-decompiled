/* Finds the object that a simulation entity stands for. */

#ifndef SIMULATION_ENTITY_OBJECT_H
#define SIMULATION_ENTITY_OBJECT_H

/* Returns the local object index for a simulation entity. Takes the full identifier, the slot and the salt that
   tells successive entities in one slot apart. Returns NONE if the identifier is NONE or stale, the entity
   has no object or the entity type's has_live_object method reports no live object. */
long __fastcall simulation_entity_get_object(long entity_identifier);

#endif
