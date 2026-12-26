/* Actors and their known props need new locations when the structure BSP changes. */

#ifndef ACTOR_LOCATION_AND_UNIT_STATE_H
#define ACTOR_LOCATION_AND_UNIT_STATE_H

/* Releases firing positions and returns whether the actor can activate in g_scenario_loaded_structure. */
bool __fastcall actor_update_bsp_locations(long actor_index);

/* Whether the actor is active and in combat: its threat_level is 3 or more, at most 20 seconds of
   state_ticks have passed, and it does not run the retreat group (behavior type 0x38). */
bool __fastcall actor_is_engaged_in_combat(long actor_index);

// Request death for the unit or the whole swarm. Unless kept, the actor counts as a casualty immediately.
void __fastcall actor_request_death(long actor_index, bool silent, bool keep_actor);

bool __fastcall actor_toggle_unit_cloaking(long actor_index, bool enable);

#endif
