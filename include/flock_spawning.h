/* Spawning a creature at an active flock source and choosing a random destination if one exists. */

#ifndef FLOCK_SPAWNING_H
#define FLOCK_SPAWNING_H

/* Creates a creature, links it to the flock and returns its object index.
   It chooses an active spawn point by weight, with equal chances if the total is nonpositive.
   Returns NONE if the creature tag is missing, signed_active_spawn_mask is zero or has bit 15 set,
   no spawn point is chosen or the creature cannot be created and linked to the flock. */
long __stdcall flock_spawn_member(long flock_datum_index);

#endif
