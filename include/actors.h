/* An actor can pursue a target aggressively. */

#ifndef ACTORS_H
#define ACTORS_H

/* Only a change updates the flag. For a non-swarm actor it also updates the unit and resets the pursuit trigger. */
void __fastcall actor_set_aggressive_pursuit(long actor_index, bool enabled);

#endif
