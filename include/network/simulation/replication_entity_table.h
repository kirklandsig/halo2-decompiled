/* Declares the functions that manage the table of slots for the entities that machines in a network game share.
   The slot index and a sequence number form an entity's handle, which distinguishes a new occupant from the old one.
   A chain is a set of linked entities that appear and disappear together. A channel tracks what one other machine
   knows. The table's owner is the simulation entity database, which holds the data of the entities. */

#ifndef REPLICATION_ENTITY_TABLE_H
#define REPLICATION_ENTITY_TABLE_H

#include "base_definitions.h"
#include "simulation_entity_table.h"

enum { k_items_per_creation = 2 };

/* replication_entity_channel.h defines the table, its slots and the channels that share it. */
struct s_replication_entity_table;
class c_replication_entity_channel;

/* The receive block carries this pair for each chain member, creation data first and then state. */
struct s_replication_entity_creation
{
	s_update_block payloads[k_items_per_creation];
};
CHECK_SIZE(s_replication_entity_creation, 0x10);

/* Copies the handles of a chain from this member through the tail and returns the number copied. NONE gives zero.
   This function and the next need room for a full chain of four handles. */
long __fastcall replication_table_get_chain(s_replication_entity_table *entities, long handle, long *handles);

/* Finds the chain that contains handle, copies its handles from head to tail and returns their number. On a miss
   returns zero, leaving the last chain examined in handles if there was one. */
long __fastcall replication_table_find_in_chains(s_replication_entity_table *entities, long *handles, long handle);

/* Reserves a slot and returns its index. Searches from the slot after the previous allocation, wrapping once.
   Returns NONE when the table is full. */
long __fastcall replication_table_allocate(s_replication_entity_table *entities);

/* Gives a reserved slot to a new local entity and returns its handle. Advances the slot's sequence and queues the
   creation on each channel. */
long __fastcall replication_table_create(s_replication_entity_table *entities, long slot_index);

/* Creates a chain of two to four local entities and returns true if it reserves and links all the slots.
   It fills handles from tail to head, with the head at index zero.
   On failure it returns false and leaves any slots already reserved in use. */
bool __fastcall replication_table_create_chain(s_replication_entity_table *entities, long count, long *handles);

/* Removes a received entity from the game and frees its data and slot immediately. */
void __fastcall replication_table_release(s_replication_entity_table *entities, long handle);

/* Releases all members of a received chain. Takes handles in head-to-tail order. Breaks all links and then releases
   the members from the tail. */
void __fastcall replication_table_release_chain(s_replication_entity_table *entities, long count, const long *handles);

/* Releases the entities of each channel and clears all slots. The owner and the channels stay attached. Each channel
   treats its outstanding packets as lost and keeps both deletion counts as they stand after those losses. */
void __fastcall replication_table_reset(s_replication_entity_table *entities);

/* Starts an empty table with no owner or channels. */
void __fastcall replication_table_initialize(s_replication_entity_table *entities);

/* Removes the entity from the game and queues deletion on every attached channel. Frees the entry
   and slot immediately if no channel needs to send the deletion. */
void __fastcall replication_table_queue_deletion(s_replication_entity_table *entities, long handle);

/* Removes a chain from the game and queues its deletion on every attached channel, from tail to head. handle must
   name the head. Frees the whole chain immediately if no channel needs to send the head's deletion. */
void __fastcall replication_table_queue_deletion_chain(s_replication_entity_table *entities, long handle);

/* Marks fields of an entity as changed on every channel. A known entity with no pending deletion counts as a new
   update if its old field mask is empty, even when the supplied mask is zero. */
void __fastcall replication_table_mark(s_replication_entity_table *entities, long handle, dword dirty_fields);

/* Makes the entities of the old host local when this machine becomes the host. Queues the deletion of each entity
   that the owner does not accept, or of its whole chain. Advances the sequences of all occupied slots and their
   links together. */
void __fastcall replication_table_take_ownership(s_replication_entity_table *entities);

/* Attaches a channel and queues the creation of all local entities on it, except those marked for deletion.
   The definition compares against the state built from creation data and can request unchanged fields too. */
void __fastcall replication_table_attach_channel(
	s_replication_entity_table *entities, long channel_index, c_replication_entity_channel *channel);

/* Links all slots of a received chain before the owner creates its members. For each member, entity_type_list
   gives its type and update_masks selects the fields of its initial update. The owner takes the payloads and clears
   their entries in creations. */
void __fastcall replication_table_add_chain(
	s_replication_entity_table *entities, long count, const long *handles, const long *entity_type_list,
	const long *update_masks, s_replication_entity_creation *creations);

#endif
