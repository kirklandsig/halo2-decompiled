/* An actor can pursue a target aggressively. */

#ifndef ACTORS_H
#define ACTORS_H

/* Turns aggressive pursuit on or off. If the setting is unchanged, nothing happens.
   For a non-swarm actor, a change also updates the unit's flag and clears has_handled_pursuit_action. */
void __fastcall actor_set_aggressive_pursuit(long actor_index, bool enabled);

#endif
