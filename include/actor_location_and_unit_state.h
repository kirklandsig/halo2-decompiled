/* When the structure BSP changes, actors relocate themselves and their known props.
   An actor also tracks combat and can request cloaking or death for its unit. */

#ifndef ACTOR_LOCATION_AND_UNIT_STATE_H
#define ACTOR_LOCATION_AND_UNIT_STATE_H

/* Releases firing positions and returns whether the actor can activate in g_scenario_loaded_structure. */
bool __fastcall actor_update_bsp_locations(long actor_index);

/* An awake actor counts as engaged at threat level 3 or above for up to 20 seconds
   in its current state, unless it is running the retreat group. */
bool __fastcall actor_is_engaged_in_combat(long actor_index);

/* Request death for the unit or the whole swarm. Unless keep_actor is set, unlink the actor
   immediately and count it as a casualty. */
void __fastcall actor_request_death(long actor_index, bool silent, bool keep_actor);

/* Enable camouflage or begin fading it out. Return false if the actor has no unit. */
bool __fastcall actor_toggle_unit_cloaking(long actor_index, bool enable);

#endif
