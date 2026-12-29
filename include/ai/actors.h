/* Aggressive pursuit gives ordinary melee high priority when the actor and target qualify.
   It gives hazard avoidance and driver evasion no priority. */

#ifndef ACTORS_H
#define ACTORS_H

/* Turns aggressive pursuit on or off. If the setting is unchanged, nothing happens.
   For a non-swarm actor, a change also updates the unit's flag and clears has_handled_pursuit_action.
   This lets a biped try the flinch animation once per aggressive pursuit. */
void __fastcall actor_set_aggressive_pursuit(long actor_index, bool enabled);

#endif
