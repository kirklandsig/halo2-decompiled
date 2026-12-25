/* A unit mirrors its actor's aggressive pursuit flag. */

#ifndef ACTORS_H
#define ACTORS_H

/* Turns aggressive pursuit on or off. For an actor with a unit (not a swarm), flag 0x20 of the unit
   mirrors it, and each change clears has_triggered_pursuit. */
void __fastcall actor_set_aggressive_pursuit(long actor_index, bool value);

#endif
