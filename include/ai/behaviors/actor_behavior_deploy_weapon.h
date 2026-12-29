/* The actor sets up its weapon at a marked deployment point or a point supplied by a command script.
   It tries to enter the first seat that controls the weapon if that seat is empty.
   Several behaviors share the callback that clears an index when its actor, prop reference
   or object disappears. */

#ifndef ACTOR_BEHAVIOR_DEPLOY_WEAPON_H
#define ACTOR_BEHAVIOR_DEPLOY_WEAPON_H

struct s_deploy_weapon_slot_state;
struct s_slot;
struct s_slot_action_handler;

extern s_slot_action_handler g_actor_behavior_deploy_weapon;

/* Saves a script point reference for weapon deployment. NONE or an invalid reference leaves the request
   unchanged. The high 16 bits select a scenario point set and the low 16 select a point in it. */
void __fastcall actor_deployment_set_script_point(s_deploy_weapon_slot_state *state, long reference);

/* Clears the index at slot offset 0x10 to NONE if it matches index. Depending on the behavior this can
   be an actor, a prop reference or an object such as the deployed weapon. */
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index);

#endif
