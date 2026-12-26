/* Finds the object that a simulation entity stands for. */

#ifndef SIMULATION_ENTITY_OBJECT_H
#define SIMULATION_ENTITY_OBJECT_H

/* Takes the full entity identifier, including its salt. Returns the local object index or NONE
   if the identifier is NONE or stale, the object index is NONE or the definition's has_live_object
   reports no live object. */
long __fastcall simulation_entity_get_object(long entity_index);

#endif
