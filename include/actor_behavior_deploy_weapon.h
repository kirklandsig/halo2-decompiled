/* The actor sets up its weapon at a marked firing position or a point supplied by a command script, then
   takes the seat that controls it. */

#ifndef ACTOR_BEHAVIOR_DEPLOY_WEAPON_H
#define ACTOR_BEHAVIOR_DEPLOY_WEAPON_H

struct s_slot_82;
struct s_slot;
struct s_slot_handler_2;

extern s_slot_handler_2 g_actor_behavior_deploy_weapon;

/* Saves a valid point from the command script as the requested deployment position. */
void __fastcall actor_deployment_set_script_point(s_slot_82 *state, long reference);

/* Forgets a removed actor, prop or object if its index matches the one stored at the same place as the
   deployed weapon. */
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index);

#endif
