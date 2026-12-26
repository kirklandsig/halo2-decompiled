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

/* Sets or clears the actor's boost request. A nonflying actor cannot start a boost while its
   vehicle is airborne. In that case the existing request stays as it is. Clearing the request
   is always allowed. */
void __fastcall actor_set_boost(long actor_index, bool enabled);

/* Sets the actor's alert state and resets its decay timer. Requests above fast notice (3)
   have no effect. Inactive (0) and baseline (1) erase memories of props (objects or swarms).
   Hazard (2) ends searches for those props but keeps the memories. */
void __fastcall actor_set_alert_state(long actor_index, short alert_state);

/* Requests a grenade throw and saves the time of it if the unit accepts. */
bool __fastcall actor_request_grenade_throw(long actor_index);

/* Clear the support ally if it was removed. Notify all running behaviors.
   Only the first four receive their slot. */
void __fastcall actor_on_actor_removed(long actor_index, long removed_actor_index);

/* The unit or at least one swarm member must have a root object inside the structure
   whose placement is not hidden. */
bool __fastcall actor_can_activate(long actor_index);

/* Activates or deactivates the actor and updates the count of active actors.
   Activation wakes the actor's clump, a group of nearby teammates, if it is asleep.
   Deactivation records the time. An unchanged state does neither. Only activation can fail. */
bool __fastcall actor_change_activation(long actor_index, bool active);

/* Require an actor that can activate, then test the root object's cluster against the bit mask.
   In a swarm, different creatures can satisfy the activation and cluster tests. */
bool __fastcall actor_is_in_active_clusters(long actor_index, const dword *clusters);

/* Release firing positions and apply the order's alertness, camouflage and movement rules.
   An actor avoiding vehicles asks to get out unless a command script controls it. NULL clears the
   order without changing alertness. */
void __fastcall actor_apply_squad_orders(long actor_index, s_scenario_order const *order);

#endif
