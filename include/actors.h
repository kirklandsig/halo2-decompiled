/* A unit mirrors its actor's aggressive pursuit flag. */

#ifndef ACTORS_H
#define ACTORS_H

// A change also updates the unit and resets the pursuit trigger for a non-swarm actor.
void __fastcall actor_set_aggressive_pursuit(long actor_index, bool enabled);

#endif
