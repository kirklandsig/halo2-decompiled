/* Storage for a fixed-size hash table. The buckets follow the header, then the nodes. */

#ifndef FIXED_HASH_TABLE_LAYOUT_H
#define FIXED_HASH_TABLE_LAYOUT_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_hash_table_name_length = 0x20
};

class c_data_allocator;

/* A node belongs to a bucket or the free list. The table copies data_size bytes into data
   and stores the key itself, even when it is a pointer. */
struct hash_node
{
	void *key;
	dword hash;
	hash_node *next;
	byte data[1]; /* Start of data_size bytes. */
};
CHECK_OFFSET(hash_node, data, 0xc);

typedef dword (__stdcall *hash_table_hash_proc)(const void *key);
/* Returns true when the two keys are equal. */
typedef bool (__stdcall *hash_table_compare_proc)(const void *key_a, const void *key_b);

/* The allocator reserves maximum_count nodes. Each bucket heads a chain of entries.
   Consecutive nodes are offsetof(hash_node, data) + data_size bytes apart.
   s_firing_position_owner_table in globals.h is a view of the start of this header. Its two callbacks
   take the key as a long, because the keys of that table are firing position references.
   The table is part of the game state. After a load, firing_position_owners_after_load restores
   its callbacks (game_state_module_callbacks.cpp). */
struct hash_table
{
	char name[k_hash_table_name_length];
	dword bucket_count;
	long maximum_count;
	long data_size;
	hash_table_hash_proc hash_proc;
	hash_table_compare_proc compare_proc;
	c_data_allocator *allocator;
	hash_node *free_list;
	hash_node *buckets[1]; /* Start of bucket_count pointers. */
};
CHECK_OFFSET(hash_table, allocator, 0x34);
CHECK_OFFSET(hash_table, buckets, 0x3c);
CHECK_SIZE(hash_table, 0x40);

#endif
