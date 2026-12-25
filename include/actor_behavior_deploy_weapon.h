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

/* Clears the deployed weapon when that object goes away. The support of an ally (0xb) uses the same
   function: it keeps the ally's index at the same place in its state. */
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);

extern s_slot_handler_2 g_actor_behavior_deploy_weapon;

#endif
