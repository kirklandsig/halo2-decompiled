/* Update location records for actors and their props when the loaded section of the level
   (BSP) changes. Props represent the objects and swarms an actor knows about.
   The other three functions are a second subject. They test whether an actor is engaged in combat,
   request its death and control the camouflage of its unit. */

#ifndef ACTOR_LOCATION_AND_UNIT_STATE_H
#define ACTOR_LOCATION_AND_UNIT_STATE_H

/* Updates the locations of the actor and its props for the loaded section of the level.
   Returns whether the actor can activate in g_scenario_loaded_structure.
   Before testing activation, mark investigation searches to restart at the last known
   position and release firing positions. On success, update the actor's and props' locations. */
bool __fastcall actor_update_bsp_locations(long actor_index);

/* Return true if the actor still counts as engaged in combat.
   The actor must be awake, with a threat level above _threat_search_complete and at most
   20 seconds of combat inactivity. Any _behavior_retreat_group on its behavior stack rules out engagement. */
bool __fastcall actor_is_engaged_in_combat(long actor_index);

/* Request death for the unit or the whole swarm. With silent set, the death suppresses the normal
   damage reaction. Unless keep_actor is set, free the actor immediately and count it as a casualty.
   This invalidates actor_index. */
void __fastcall actor_request_death(long actor_index, bool silent, bool keep_actor);

/* Enable the unit's camouflage, or begin fading it out if enable is false.
   Return true if the unit receives the request. Return false if the actor has no unit. */
bool __fastcall actor_toggle_unit_cloaking(long actor_index, bool enable);

#endif
