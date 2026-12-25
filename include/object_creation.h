/* The creation of an object from its placement data: the header and the object's memory are allocated and
   filled, the blocks for its nodes, regions, colors and animation are added, and the functions of its
   type run. */

#ifndef OBJECT_CREATION_H
#define OBJECT_CREATION_H

/* Creates an object from the placement filled by object_placement_set_defaults. */
long __stdcall object_new_from_placement(void *creation);

#endif
