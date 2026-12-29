/* Creates and deletes simulation entities, marks their changes and sends events to other machines.
   The host links objects to simulation entities, the records that keep an object the same on all machines, and
   marks them for updates. Events use those links to name the same objects on other machines.
   Two helpers for any object are here too. One wakes an object and its parents, the other gets its
   position in the world. */

#ifndef SIMULATION_ENTITY_CREATE_H
#define SIMULATION_ENTITY_CREATE_H

#include "base_definitions.h"

union point3f;

/* Creates an entity and returns its identifier, or NONE on failure.
   Only the distributed host creates one. entity_type is an e_simulation_entity_type.
   object_index names the object that the entity stands for. It is the group number for breakable surfaces
   and NONE for game engine globals. */
long __fastcall simulation_entity_new(long entity_type, long object_index);

/* Returns true and fills identifiers only if it reserves the whole chain for an object and its variant children.
   Variant children are objects that the model variant attaches to the parent, such as a turret.
   Only the distributed host reserves a chain. Its two to four entities are created and deleted together.
   The caller attaches the identifiers to the objects and captures their initial state. */
bool __fastcall simulation_entities_new(
	long *identifiers, long count, long const *entity_type_list, long const *object_indices);

/* Clears the entity's link to the object in a distributed game.
   Only the slot bits of identifier select the entry. object_index is unused.
   For locally owned entities, queues deletion of a single entity or a whole chain at its head.
   Other chain members make no deletion request. */
void __fastcall simulation_entity_delete(long identifier, long object_index);

/* Marks fields of a locally owned entity for comparison with the game by entry_table_flush_updates.
   Only the distributed host sets these marks. Only the slot bits of identifier are used.
   Each bit in mask selects one field. */
void __fastcall simulation_entity_mark_changed(long identifier, dword mask);

/* Marks an object and every object that it is attached to as awake, so that they are updated. Does nothing
   if the object is awake already. */
void __fastcall object_wake_with_parents(long object_index);

/* Writes the world position through the parent node for an attached object and returns result. */
point3f *__fastcall object_get_world_position(long object_index, point3f *result);

/* Returns the entity type or NONE. Variant children use is_root set to false, so vehicles become turrets
   and weapons get no entity. Scenery needs a model with damage regions or joints. */
long __fastcall simulation_entity_type_from_definition(long tag_index, bool is_root);

/* Queues an event of type (an e_simulation_event) for the other machines. The host excludes the player's machine.
   A view represents another machine in the simulation. It can receive events once its connection is established.
   If player_index is NONE or the machine is unknown, every established view is eligible.
   Both senders take the address of up to two object indices and the payload size in bytes.
   timeout limits how long an event can wait to be sent, in milliseconds. NONE sets no fixed limit.
   The host looks up entities it owns and a client looks up entities another machine owns.
   A missing first entity cancels the event. A missing second entity is allowed. */
void __stdcall simulation_event_send_excluding_player(
	long player_index, long type, long count, long object_indices, long size, void const *data,
	long timeout);

/* Queues an event for the machine of one player. Only the distributed host does so. Skips the event if
   player_index is NONE or the machine cannot be found. */
void __stdcall simulation_event_send_to_player(
	long player_index, long type, long count, long object_indices, long size, void const *data,
	long timeout);

#endif
