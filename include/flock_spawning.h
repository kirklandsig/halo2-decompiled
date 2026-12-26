/* Spawning a creature at an active flock source and choosing a random destination if one exists. */

#ifndef FLOCK_SPAWNING_H
#define FLOCK_SPAWNING_H

/* Chooses by weight, or with equal chances for a nonpositive total. Returns the new object index
   or NONE without a creature tag, an active source or a successful creation. */
long __stdcall flock_spawn_member(long flock_datum_index);

#endif
