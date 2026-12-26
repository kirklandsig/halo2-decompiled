/* The entity slots that all channels share. */

#ifndef REPLICATION_ENTITY_TABLE_H
#define REPLICATION_ENTITY_TABLE_H

#include "base_definitions.h"
#include "simulation_entity_table.h"

struct s_replication_entity_table;
class c_replication_entity_channel;

/* What the message of a chain has for each of its members: an item with the creation data and one with the state. */
enum { k_items_per_creation = 2 };

struct s_replication_entity_creation
{
	s_update_block payloads[k_items_per_creation];
};
CHECK_SIZE(s_replication_entity_creation, 0x10);

long __fastcall replication_table_get_chain(s_replication_entity_table *entities, long handle, long *handles);

/* Copies the whole chain containing the handle and returns its length, or zero if no chain matches. */
long __fastcall replication_table_find_in_chains(s_replication_entity_table *entities, long *handles, long handle);

/* Searches from the slot after the last allocation and wraps once. Returns NONE when the table is full. */
long __fastcall replication_table_allocate(s_replication_entity_table *entities);

/* Advances the slot sequence and queues the new local entity for creation on every attached channel. */
long __fastcall replication_table_create(s_replication_entity_table *entities, long index);

/* Builds a chain of up to k_maximum_replication_chain_length handles from the tail back to the head. If allocation fails, the slots
   already reserved remain in use. */
bool __fastcall replication_table_create_chain(s_replication_entity_table *entities, long count, long *handles);

void __fastcall replication_table_release(s_replication_entity_table *entities, long handle);
void __fastcall replication_table_release_chain(s_replication_entity_table *entities, long count, const long *handles);
void __fastcall replication_table_reset(s_replication_entity_table *entities);
void __fastcall replication_table_initialize(s_replication_entity_table *entities);

/* Queues deletion on every attached channel. The owner can release the slot immediately if no channel
   needs to send the deletion. */
void __fastcall replication_table_queue_deletion(s_replication_entity_table *entities, long handle);

/* Queues deletions from tail to head. An empty head mask lets the whole chain be released at once. */
void __fastcall replication_table_queue_deletion_chain(s_replication_entity_table *entities, long handle);

/* Marks fields on every channel. A known entity with no pending deletion counts as a new update if its old
   field mask is empty, even when the supplied mask is zero. */
void __fastcall replication_table_mark(s_replication_entity_table *entities, long handle, dword dirty_fields);

/* Takes ownership of remote entities and queues rejected entities or chains for deletion. Advances the
   sequences of all occupied slots and their links together. */
void __fastcall replication_table_take_ownership(s_replication_entity_table *entities);

/* Queues existing local entities and their pending fields for a new sender, skipping pending deletions. */
void __fastcall replication_table_attach_sender(
	s_replication_entity_table *entities, long channel_index, c_replication_entity_channel *sender);

/* Installs all links in the received chain before notifying the owner about individual members. */
void __fastcall replication_table_add_chain(
	s_replication_entity_table *entities, long count, const long *handles, const long *handler_indices,
	const long *update_masks, s_replication_entity_creation *creations);

#endif
