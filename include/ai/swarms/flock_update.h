/* Spawning, steering and removing the members of one flock each AI tick. */

#ifndef FLOCK_UPDATE_H
#define FLOCK_UPDATE_H

/* Updates spawning, steering and removal for one flock each AI tick.
   Only active flocks in the loaded structure count down to spawning. Even an inactive flock
   there still updates members. More than three seconds with the member's object inactive
   marks it for deletion. The next member update requests deletion. */
void __fastcall flock_update(long flock_index);

#endif
