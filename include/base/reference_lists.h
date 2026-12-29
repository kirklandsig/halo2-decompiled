/* Lists of references in a pool. Each reference has a key and a link to the next reference.
   It can also hold data of its own. */

#ifndef REFERENCE_LISTS_H
#define REFERENCE_LISTS_H

#include "base_definitions.h"

struct s_record_pool;

/* Creates a pool with room for maximum_count references and returns null if allocation fails.
   Each reference stores size bytes of payload after an s_data_reference header.
   Activate the pool before allocating references. record_pool_activate in data_array.h does this. */
s_record_pool *__fastcall reference_list_create_pool(char const *name, long size, long maximum_count);

/* Copies payload_size bytes into the payload of the first reference with the requested key.
   Leaves the list unchanged if the key is absent. */
void __fastcall reference_list_update_payload(
	s_record_pool *pool, long *head, long key, long payload_size, void const *payload);

/* Unlinks and frees the first reference with the requested key. */
void __fastcall reference_list_unlink_first_match(s_record_pool *pool, long *head, long key);

bool __fastcall reference_list_has_key(long *head, s_record_pool *pool, long key);

/* Free the list starting at index. NONE denotes an empty list. */
void __fastcall reference_list_free(s_record_pool *pool, long index);

#endif
