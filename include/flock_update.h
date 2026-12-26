/* Spawning, steering and removing the members of one flock each AI tick. */

#ifndef FLOCK_UPDATE_H
#define FLOCK_UPDATE_H

/* Only active flocks in the loaded structure count down to spawning. Even an inactive flock
   there still updates members. Over three seconds without steering marks a member for deletion
   on the next update. */
void __fastcall flock_update(long flock_index);

#endif
