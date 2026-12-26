/* When the structure BSP changes, actors relocate themselves and their known props.
   An actor also tracks combat and can request cloaking or death for its unit. */

#ifndef ACTOR_LOCATION_AND_UNIT_STATE_H
#define ACTOR_LOCATION_AND_UNIT_STATE_H

/* Releases firing positions before testing whether the actor can activate in g_scenario_loaded_structure.
   On success, updates the actor's and known props' locations and marks investigation searches for restart. */
bool __fastcall actor_update_bsp_locations(long actor_index);

/* An awake actor counts as engaged above _threat_search_complete for up to 20 seconds
   of combat inactivity, unless it is running the retreat group. */
bool __fastcall actor_is_engaged_in_combat(long actor_index);

/* Request death for the unit or the whole swarm. Unless keep_actor is set, unlink the actor
   immediately and count it as a casualty. */
void __fastcall actor_request_death(long actor_index, bool silent, bool keep_actor);

/* Enable camouflage or begin fading it out. Return false if the actor has no unit. */
bool __fastcall actor_toggle_unit_cloaking(long actor_index, bool enable);

#endif
