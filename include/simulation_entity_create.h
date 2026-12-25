/* Creates and deletes the simulation entities that keep objects the same on all machines of a distributed
   network game, marks their changes and sends events about them. */

#ifndef SIMULATION_ENTITY_CREATE_H
#define SIMULATION_ENTITY_CREATE_H

#include "base_definitions.h"

union point3f;

/* On the distributed host, creates an entity and returns its identifier or NONE on failure. object_index
   is the group number for breakable surfaces and NONE for game engine globals. */
long __fastcall simulation_entity_new(long handler_index, long object_index);

/* On the distributed host, links up to four joined objects to a chain of entities. No object gets an
   entity unless the whole chain succeeds. */
bool __fastcall simulation_entities_new(
	long *identifiers, long count, long const *handler_indices, long const *object_indices);

/* Detaches the entity from its object. */
void __fastcall simulation_entity_delete(long identifier, long object_index);

/* On the host, marks fields of a locally owned entity for comparison with the game at the next flush.
   index is the entity identifier. Each bit in mask selects one field. */
void __fastcall simulation_entity_mark_changed(long index, dword mask);

/* Marks an object and every object that it is attached to as awake, so that they are updated. Does nothing
   if the object is awake already. */
void __fastcall object_wake_with_parents(long object_index);

/* Gets the object's position in the world, through its parent's node when it is attached. */
point3f *__fastcall object_get_world_position(long object_index, point3f *result);

/* Returns the network entity type or NONE. For attached variant objects, flag is false, so vehicles become
   turrets (15 instead of 12) and weapons have no entity. Scenery (kind 6) needs a model with damage
   regions or joints. */
long __fastcall simulation_entity_type_from_definition(long tag_index, bool flag);

/* Only the host excludes a player's machine. */
void __stdcall simulation_event_send_excluding_player(
	long player_index, long type, long count, long object_indices, long size, void const *data,
	long timeout);

/* Sends an event about up to two objects from the host to the machine of one player. object_indices points
   to an array of object indices. If the host does not own the first entity, nothing is sent. */
void __stdcall simulation_event_send_to_player(
	long player_index, long type, long count, long object_indices, long size, void const *data,
	long timeout);

#endif
