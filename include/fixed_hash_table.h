/* Fixed-size tables for font characters, firing position owners and transparent planes.
   Each table keeps its buckets, occupied nodes and free nodes in one allocation. */

#ifndef FIXED_HASH_TABLE_H
#define FIXED_HASH_TABLE_H

struct hash_table;
struct hash_node;

/* Clears the buckets and puts every node on the free list. */
void __fastcall hash_table_initialize(hash_table *table);

/* Stores the key itself and copies data_size bytes of data. Returns false if the table is full.
   A duplicate key hides the previous entry until the new one is removed. */
bool __fastcall hash_table_insert_copy(hash_table *table, void *key, const void *data);

/* Returns the first node with the same hash and an equal key, or null. */
hash_node *__fastcall hash_table_lookup_node(hash_table *table, void *key);

/* Returns the first node with an equal key in the selected bucket to the free list.
   Unlike lookup, skips the stored hash comparison. Returns false if the key is absent. */
bool __fastcall hash_table_remove(hash_table *table, void *key);

#endif
