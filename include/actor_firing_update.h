/* One tick of an actor's shooting: its target, the state of its burst, its aim, and the triggers that
   actor_apply_unit_controls hands to the unit. */

#ifndef ACTOR_FIRING_UPDATE_H
#define ACTOR_FIRING_UPDATE_H

/* A pending grenade attempt takes priority over gunfire. */
void __stdcall actor_update_weapon_fire(long actor_index);

#endif
