/* The behavior of an actor that carries a deployable weapon (0x82): it goes to a firing position marked
   for this, or to a point given by its command script, sets the weapon up there and takes the seat that
   controls it. */

#ifndef ACTOR_BEHAVIOR_DEPLOY_WEAPON_H
#define ACTOR_BEHAVIOR_DEPLOY_WEAPON_H

struct s_slot_82;
struct s_slot;
struct s_slot_handler_2;

/* Saves a valid point from the command script as the requested deployment position. */
void __fastcall actor_deployment_set_script_point(s_slot_82 *state, long reference);

/* Clears a matching index at slot +0x10 for behaviors that share this callback. */
void __stdcall actor_behavior_clear_matching_slot_index(long actor_index, s_slot *slot, long index);

extern s_slot_handler_2 g_actor_behavior_deploy_weapon;

#endif
