/* A hash table of fixed size, used for the font characters, the owners of firing positions and the
   transparent planes: a header with a name, the buckets, then maximum_count nodes with data_size bytes
   of data each, all in one allocation. */

#ifndef FIXED_HASH_TABLE_H
#define FIXED_HASH_TABLE_H

struct hash_table;
struct hash_node;

/* Empties the table and puts every node on the free list. A node has 12 bytes before its data. */
void __fastcall hash_table_initialize(hash_table *table);

/* Adds a copy of data under a key; false when the table is full. It does not look for the key first: a
   second entry with the same key hides the first one until it is removed. */
bool __fastcall hash_table_insert_copy(hash_table *table, void *key, const void *data);

/* Returns the node that holds the key, or null. */
hash_node *__fastcall hash_table_lookup_node(hash_table *table, void *key);

bool __fastcall hash_table_remove(hash_table *table, void *key);

#endif
