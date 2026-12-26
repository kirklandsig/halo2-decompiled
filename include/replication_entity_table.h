/* A network game gives each entity a slot and a sequence number. Together they form a handle
   that distinguishes a new occupant from the old one. Linked entities appear and disappear together. */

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

/* Copies handles from this member through the tail and returns the number copied. NONE gives zero.
   Both searches need room for a full chain of four handles. */
long __fastcall replication_table_get_chain(s_replication_entity_table *entities, long handle, long *handles);

/* Searches from each head and returns the length of the chain containing handle. On a miss returns
   zero, leaving the last chain examined in handles if there was one. */
long __fastcall replication_table_find_in_chains(s_replication_entity_table *entities, long *handles, long handle);

/* Reserves a slot and returns its index. Searches from the slot after the previous allocation, wrapping once.
   Returns NONE when the table is full. */
long __fastcall replication_table_allocate(s_replication_entity_table *entities);

/* Advances the reserved slot's sequence, queues creation on each channel and returns the new handle. */
long __fastcall replication_table_create(s_replication_entity_table *entities, long slot_index);

/* Reserves two to four slots and fills handles from tail to head, with the head at index zero.
   On failure returns false and leaves any slots already reserved in use. */
bool __fastcall replication_table_create_chain(s_replication_entity_table *entities, long count, long *handles);

/* Removes a received entity from the game and frees its data and slot immediately. */
void __fastcall replication_table_release(s_replication_entity_table *entities, long handle);

/* Takes handles in head-to-tail order. Breaks all links before releasing the tail first. */
void __fastcall replication_table_release_chain(s_replication_entity_table *entities, long count, const long *handles);

/* Clears each channel and all slots, keeping the owner and channels attached. */
void __fastcall replication_table_reset(s_replication_entity_table *entities);

/* Starts an empty table with no owner or channels. */
void __fastcall replication_table_initialize(s_replication_entity_table *entities);

/* Removes the entity from the game and queues deletion on every attached channel. Frees the entry
   and slot immediately if no channel needs to send the deletion. */
void __fastcall replication_table_queue_deletion(s_replication_entity_table *entities, long handle);

/* handle must name the head. Queues deletions from tail to head and frees the whole chain immediately
   if no view needs to send the head's deletion. */
void __fastcall replication_table_queue_deletion_chain(s_replication_entity_table *entities, long handle);

/* Marks fields on every channel. A known entity with no pending deletion counts as a new update if its old
   field mask is empty, even when the supplied mask is zero. */
void __fastcall replication_table_mark(s_replication_entity_table *entities, long handle, dword dirty_fields);

/* Takes ownership of remote entities and queues rejected entities or chains for deletion. Advances the
   sequences of all occupied slots and their links together. */
void __fastcall replication_table_take_ownership(s_replication_entity_table *entities);

/* Queues local entities for a new sender, skipping pending deletions. The initial update covers
   fields that differ from the state the receiver can build from creation data. */
void __fastcall replication_table_attach_sender(
	s_replication_entity_table *entities, long channel_index, c_replication_entity_channel *sender);

/* Installs all links in the received chain before notifying the owner about individual members. */
void __fastcall replication_table_add_chain(
	s_replication_entity_table *entities, long count, const long *handles, const long *handler_indices,
	const long *update_masks, s_replication_entity_creation *creations);

#endif
