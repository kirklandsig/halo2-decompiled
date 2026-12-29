// @flags /O2 /arch:SSE /Gr
/* Lists of references in a pool: each reference has a key, may have data of its own, and names the next one. The
   scripts' object lists and the cluster partitions keep their members in such lists.
   Each reference starts with an s_data_reference (cluster_reference_lists.h). Its data_index is the key.
   The low half of each index selects a pool slot. The high half distinguishes successive uses of it. */

#include "cluster_reference_lists.h"
#include "reference_lists.h"
#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "slot_handler.h"
#include <string.h>
#include "record_pool.h"
#include "string_format.h"

enum
{
	k_reference_label_capacity = 256,
	k_aligned_reference_size = 32,
	k_reference_alignment_bits = 5,
	k_byte_alignment_bits = 0
};

// Creates a pool for reference lists. Each record holds a reference header with a key and a link
// to the next reference, followed by size bytes of payload.
// Only records whose total size equals k_aligned_reference_size get the extra alignment.
// @retail 0x296270
s_record_pool *reference_list_create_pool(char const *name, long size, long maximum_count)
{
	s_record_pool *result = NULL;
	char label[k_reference_label_capacity];
	string_format_bounded(label, sizeof(label), "%s reference", name);
	// Before the header size is added, the payload size is read from the stack to match the original's code.
	long *size_reference = &size;
	size = *(volatile long *)size_reference + (long)sizeof(s_data_reference);
	if (size == k_aligned_reference_size)
		result = data_new(label, maximum_count, size, k_reference_alignment_bits, g_game_state_allocator);
	else
		result = data_new(label, maximum_count, size, k_byte_alignment_bits, g_game_state_allocator);
	return result;
}

// Copies a new payload into the first reference with the requested key.
// @retail 0x2962e0
void reference_list_update_payload(s_record_pool *pool, long *head, long key, long payload_size, void const *payload)
{
	long index = *head;
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & k_record_pool_index_mask) * pool->size);
		if (entry->data_index == key)
		{
			memcpy(entry + 1, payload, payload_size);
			break;
		}
		index = entry->next_reference_index;
	}
}

// Unlinks and frees the first reference with the requested key.
// @retail 0x296330
void reference_list_unlink_first_match(s_record_pool *pool, long *head, long key)
{
	while (*head != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (*head & k_record_pool_index_mask) * pool->size);
		if (entry->data_index == key)
		{
			long next = entry->next_reference_index;
			record_pool_release(pool, *head);
			*head = next;
			break;
		}
		head = &entry->next_reference_index;
	}
}

// Returns true if any reference in the list has the requested key.
// @retail 0x296370
bool reference_list_has_key(long *head, s_record_pool *pool, long key)
{
	bool result = false;
	long index = *head;
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & k_record_pool_index_mask) * pool->size);
		if (entry->data_index == key)
		{
			result = true;
			break;
		}
		index = entry->next_reference_index;
	}
	return result;
}

// Releases every pooled reference starting at the supplied list index.
// @retail 0x2963b0
void reference_list_free(s_record_pool *pool, long index)
{
	while (index != NONE)
	{
		s_data_reference *entry = (s_data_reference *)(pool->data + (index & k_record_pool_index_mask) * pool->size);
		long next = entry->next_reference_index;
		record_pool_release(pool, index);
		index = next;
	}
}
