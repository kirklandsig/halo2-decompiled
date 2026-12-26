/* The entity slots that all channels share. */

#ifndef REPLICATION_ENTITY_TABLE_H
#define REPLICATION_ENTITY_TABLE_H

#include "base_definitions.h"

struct s_handle_peers;
class c_replication_entity_channel;

/* Each chain member carries two payload items for creation data and state. */
struct s_handle_creation
{
	dword data[4];
};

long __fastcall replication_table_get_chain(s_handle_peers *peers, long handle, long *handles);

/* Copies the whole chain containing the handle and returns its length, or zero if no chain matches. */
long __fastcall replication_table_find_in_chains(s_handle_peers *peers, long *handles, long handle);

/* Searches from the slot after the last allocation and wraps once. Returns NONE when the table is full. */
long __fastcall replication_table_allocate(s_handle_peers *peers);

/* Advances the slot sequence and queues the new local entity for creation on every attached channel. */
long __fastcall replication_table_create(s_handle_peers *peers, long index);

/* Builds a chain of up to k_maximum_replication_chain_length handles from the tail back to the head. If allocation fails, the slots
   already reserved remain in use. */
bool __fastcall replication_table_create_chain(s_handle_peers *peers, long count, long *handles);

void __fastcall replication_table_release(s_handle_peers *peers, long handle);
void __fastcall replication_table_release_chain(s_handle_peers *peers, long count, const long *handles);
void __fastcall replication_table_reset(s_handle_peers *peers);
void __fastcall replication_table_initialize(s_handle_peers *peers);

/* Queues deletion on every attached channel. The owner can release the slot immediately if no channel
   needs to send the deletion. */
void __fastcall replication_table_queue_deletion(s_handle_peers *peers, long handle);

/* Queues deletions from tail to head. An empty head mask lets the whole chain be released at once. */
void __fastcall replication_table_queue_deletion_chain(s_handle_peers *peers, long handle);

/* Marks fields on every channel. A known entity with no pending deletion counts as a new update if its old
   field mask is empty, even when the supplied mask is zero. */
void __fastcall replication_table_mark(s_handle_peers *peers, long handle, dword mask);

/* Takes ownership of remote entities and queues rejected entities or chains for deletion. Advances the
   sequences of all occupied slots and their links together. */
void __fastcall replication_table_take_ownership(s_handle_peers *peers);

/* Queues existing local entities and their pending fields for a new sender, skipping pending deletions. */
void __fastcall replication_table_attach_sender(
	s_handle_peers *peers, long index, c_replication_entity_channel *sender);

/* Installs all links in the received chain before notifying the owner about individual members. */
void __fastcall replication_table_add_chain(
	s_handle_peers *peers, long count, const long *handles, const long *values, const long *others,
	s_handle_creation *blocks);

#endif
