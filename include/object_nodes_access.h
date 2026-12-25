/* Gives access to an object's node matrices, which are kept inside the object's own data. */

#ifndef OBJECT_NODES_ACCESS_H
#define OBJECT_NODES_ACCESS_H

struct transform4x3f;

/* Returns the first of an object's node matrices and stores how many there are. */
transform4x3f *__fastcall object_nodes_get(long object_index, long *node_count);

#endif
