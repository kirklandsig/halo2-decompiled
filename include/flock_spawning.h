/* Makes a new member of a flock: chooses one of the flock's spawn points, creates the creature there and
   gives it a destination. */

#ifndef FLOCK_SPAWNING_H
#define FLOCK_SPAWNING_H

/* Returns the new member's object index or NONE. */
long __stdcall flock_spawn_member(long flock_datum_index);

#endif
