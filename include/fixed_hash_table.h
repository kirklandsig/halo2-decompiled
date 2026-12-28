/* Fixed-size tables for font characters, firing position owners and transparent planes.
   Each table keeps its buckets, occupied nodes and free nodes in one allocation.
   fixed_hash_table_allocate in fixed_hash_table.cpp makes a table. Each file that calls it declares it. */

#ifndef FIXED_HASH_TABLE_H
#define FIXED_HASH_TABLE_H

struct hash_table;
struct hash_node;

/* Clears the buckets and puts every node on the free list. */
void __fastcall hash_table_initialize(hash_table *table);

/* Returns true if the table stores the key and copies data_size bytes of data.
   The table keeps the key argument itself and passes it to the callbacks. If the callbacks read
   through it, what it points to must stay valid while the entry is in the table. Firing positions
   pass a four-byte reference in place of a pointer. A full table returns false.
   A duplicate key hides the previous entry until the new one is removed. */
bool __fastcall hash_table_insert_copy(hash_table *table, void *key, const void *data);

/* Returns the first node with the same hash and an equal key, or null. */
hash_node *__fastcall hash_table_lookup_node(hash_table *table, void *key);

/* Returns true if it removes the first equal key in the selected bucket.
   It puts the node back on the free list and skips the stored hash comparison
   that lookup makes. Returns false if the key is absent. */
bool __fastcall hash_table_remove(hash_table *table, void *key);

#endif
