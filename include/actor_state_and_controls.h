/* An actor keeps timers, responds to squad orders and sends weapon, jump and boost requests to its unit.
   Sleeping and waking change the number of active actors. */

#ifndef ACTOR_STATE_AND_CONTROLS_H
#define ACTOR_STATE_AND_CONTROLS_H

#include "base_definitions.h"

struct s_scenario_order;

/* Counts down the actor's timers, clears the references that expire and counts the ticks without combat up
   to 32767. */
void __fastcall actor_update_timers(long actor_index);

/* Sets whether to lower the weapon in both the combat state and the controls sent to the unit. */
void __fastcall actor_set_weapon_lowered(long actor_index, bool enabled);

/* Requests a jump through the unit controls for this tick. */
void __fastcall actor_request_jump(long actor_index);

/* Sets or clears the boost request. An actor in a vehicle that does not fly cannot ask for a boost while
   the vehicle is in the air. The request then stays as it is. */
void __fastcall actor_set_boost(long actor_index, bool enabled);

/* Lowering alertness can make the actor forget props or end its searches. */
void __fastcall actor_set_alert_state(long actor_index, short alert_state);

/* Requests a grenade throw and saves the time of it if the unit accepts. */
bool __fastcall actor_request_grenade_throw(long actor_index);

/* Notify all running behaviors. Only the first four receive their slot. */
void __fastcall actor_on_actor_removed(long actor_index, long removed_actor_index);

/* Checks whether the unit or at least one swarm member has an enabled root object. */
bool __fastcall actor_can_activate(long actor_index);

/* Activates or deactivates the actor, which wakes a sleeping clump or saves the time, and keeps the count
   of active actors. Returns false only for an actor that cannot be activated. */
bool __fastcall actor_change_activation(long actor_index, bool active);

/* Checks whether an actor that can be activated has its unit, or a creature of its swarm, in one of the
   clusters whose bits are set. */
bool __fastcall actor_is_in_active_clusters(long actor_index, const dword *clusters);

/* Release firing positions and apply the order's alertness, camouflage and movement rules.
   An actor avoiding vehicles asks to get out unless a command script controls it. NULL clears the
   order without changing alertness. */
void __fastcall actor_apply_squad_orders(long actor_index, s_scenario_order const *order);

#endif
