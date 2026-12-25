// @flags /O2 /Gr
/* A hash table of fixed size, used for the font characters, the owners of firing positions and the
   transparent planes: a header with a name, the buckets, then maximum_count nodes with data_size bytes of
   data each, all in one allocation. The unused nodes form a free list. */

#include "base_definitions.h"
#include "data_array.h"
#include <stddef.h>
#include <string.h>
#include "fixed_hash_table.h"
#include "layout_checks.h"

/* A node. next is the next node of its bucket or of the free list, and data holds data_size bytes. The key is
   only a pointer or a value: the table does not copy what it points to. */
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

/* Empties the table and puts every node on the free list. A node has 12 bytes before its data. */
// @retail 0x13e210
void hash_table_initialize(hash_table *table)
{
	long buckets_size = table->bucket_count * sizeof(hash_node *);
	memset(table->buckets, 0, (table->data_size + (long)offsetof(hash_node, data)) * table->maximum_count + buckets_size);
	hash_node *node = (hash_node *)((byte *)table->buckets + buckets_size);
	long node_size = table->data_size + (long)offsetof(hash_node, data);
	table->free_list = NULL;
	for (long i = table->maximum_count; i > 0; i--)
	{
		node->next = table->free_list;
		table->free_list = node;
		node = (hash_node *)((byte *)node + node_size);
	}
}

__declspec(noinline) hash_table *fixed_hash_table_allocate(const char *name, long data_size, long bucket_count,
	hash_table_hash_proc hash_proc, hash_table_compare_proc compare_proc,
	long maximum_count, c_data_allocator *allocator);

/* Makes an empty table that can hold maximum_count nodes. Returns null if the allocator has no memory. */
// @retail 0x13e1a0
hash_table *fixed_hash_table_allocate(const char *name, long data_size, long bucket_count,
	hash_table_hash_proc hash_proc, hash_table_compare_proc compare_proc,
	long maximum_count, c_data_allocator *allocator)
{
	hash_table *table = (hash_table *)allocator->allocate((long)offsetof(hash_table, buckets) + bucket_count * sizeof(hash_node *) +
		maximum_count * (data_size + (long)offsetof(hash_node, data)));
	if (table)
	{
		strncpy(table->name, name, sizeof(table->name));
		table->name[sizeof(table->name) - 1] = '\0';
		table->bucket_count = bucket_count;
		table->maximum_count = maximum_count;
		table->hash_proc = hash_proc;
		table->compare_proc = compare_proc;
		table->allocator = allocator;
		table->data_size = data_size;
		hash_table_initialize(table);
	}
	return table;
}

/* Adds a copy of data under a key; false when the table is full. It does not look for the key first: a second
   entry with the same key hides the first one until it is removed. */
// @retail 0x13e270
bool hash_table_insert_copy(hash_table *table, void *key, const void *data)
{
	bool result = false;
	if (table->free_list)
	{
		dword hash = table->hash_proc(key);
		dword bucket = hash % table->bucket_count;
		hash_node *node = table->free_list;
		table->free_list = node->next;
		node->hash = hash;
		node->key = key;
		memcpy(node->data, data, table->data_size);
		node->next = table->buckets[bucket];
		table->buckets[bucket] = node;
		result = true;
	}
	return result;
}

/* Returns the node that holds the key, or null. */
// @retail 0x13e2d0
hash_node *hash_table_lookup_node(hash_table *table, void *key)
{
	dword hash = table->hash_proc(key);
	for (hash_node *node = table->buckets[hash % table->bucket_count]; node; node = node->next)
	{
		if (hash == node->hash && table->compare_proc(key, node->key))
			return node;
	}
	return NULL;
}

/* Removes the node that holds the key and returns it to the free list; false when there is none. The key is
   read through a volatile pointer to match the original's code. */
// @retail 0x13e320
bool hash_table_remove(hash_table *table, void *key)
{
	bool result = false;
	dword bucket = table->hash_proc(key) % table->bucket_count;
	hash_node *previous = NULL;
	for (hash_node *node = table->buckets[bucket]; node; node = node->next)
	{
		if (table->compare_proc(*(void *volatile *)&key, node->key))
		{
			if (!previous)
				table->buckets[bucket] = node->next;
			else
				previous->next = node->next;
			node->next = table->free_list;
			table->free_list = node;
			result = true;
			break;
		}
		previous = node;
	}
	return result;
}
