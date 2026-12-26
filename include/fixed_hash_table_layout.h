/* The bucket array and the nodes follow the header in the same allocation. */

#ifndef FIXED_HASH_TABLE_LAYOUT_H
#define FIXED_HASH_TABLE_LAYOUT_H

#include "base_definitions.h"
#include "layout_checks.h"

class c_data_allocator;

/* A node belongs to a bucket or the free list. The table copies data_size bytes into data
   and stores the key itself, even when it is a pointer. */
struct hash_node
{
	void *key;
	dword hash;
	hash_node *next;
	byte data[1];
};
CHECK_OFFSET(hash_node, data, 0xc);

typedef dword (__stdcall *hash_table_hash_proc)(const void *key);
typedef bool (__stdcall *hash_table_compare_proc)(const void *key_a, const void *key_b);

enum
{
	k_hash_table_name_length = 0x20
};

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
	hash_node *buckets[1];
};
CHECK_OFFSET(hash_table, buckets, 0x3c);
CHECK_SIZE(hash_table, 0x40);

#endif
