/* Manage an actor's control of a unit or swarm, its weapons, its team and its squad membership.
   Sample an object's motion and predict where it aims from.
   These functions also free actors and clear references to known objects (props), deleted objects
   and parts of the level that go away. */

#ifndef ACTOR_UNIT_MANAGEMENT_H
#define ACTOR_UNIT_MANAGEMENT_H

union point3f;
struct s_actor_perception_origin;

/* Return the object index of the actor's active weapon.
   Try the gunner's weapon holder first, then the actor's own unit. Return NONE if neither has a weapon. */
long __fastcall actor_find_active_weapon(long actor_index);

/* Returns the offhand weapon or NONE if the actor has none. */
long __fastcall actor_unit_offhand_weapon(long actor_index);

/* Returns true if the actor has an active non-melee weapon and its own unit, if any, permits firing.
   A gunner can use a weapon holder even without a unit of its own. */
bool __fastcall actor_can_fire(long actor_index);

/* Write the predicted point from which the object aims.
   For a living biped on foot, mode 0 uses its current eye position, 1 standing eyes at reference,
   2 crouching eyes there and 3 three offsets from reference along forward, left and up.
   Mode 3 takes a vector3f and three reals. Other units shift their eyes, head or barrel to the
   predicted position. Other objects use their bounds center. */
void __fastcall actor_predict_aim_origin(
	long object_index, long mode, point3f const *reference, void const *forward, void const *offsets,
	point3f *position);

/* Give the unit neutral controls while preserving its facing, aim and gaze. Request deactivation.
   A living unit stays active if it has an actor, a slot in the simulation's actor table or a player. */
void __fastcall actor_neutralize_unit_controls(long unit_index);

/* Sample the object's world position, stored forward direction and sight point.
   An attached object's forward direction is relative to its parent node.
   Use the head marker for a unit, or its first node if the marker is missing.
   Other objects use their world position for sight.
   Take velocity and location from the outermost parent. */
void __fastcall actor_sample_object_motion(long object_index, s_actor_perception_origin *sample);

/* Return the model variant override for a new unit, or zero if none is available.
   If the character lists one variant, return its override directly. Otherwise,
   choose at random among the least used eligible variants. */
long __fastcall actor_choose_character_variant(long tag_index);

/* Sets the team of the actor and of its unit or swarm. */
void __fastcall actor_assign_allegiance(long actor_index, short team);

/* Give units neutral controls and reset swarm creatures' orientation.
   Mark active actors for reactivation. */
void __fastcall actor_on_ai_disabled(void);

/* Give up the current claim and notify the behaviors. Clear firing position goals and history.
   When dynamic_only is set, clear only goals and history entries for positions created around
   an object while the game runs. */
void __fastcall actor_release_position_claims(long actor_index, bool dynamic_only);

/* Clears a removed prop reference from the actor's targets, threats, hazards, aim
   and gaze. Cancels a matching prop goal without erasing its stored reference.
   Then notifies the swarm and active behaviors. */
void __fastcall actor_on_prop_removed(long actor_index, long prop_ref_index);

/* Clear the actor's movement goal, path and location and its props' locations before
   updating them for the loaded section of the level (structure BSP).
   Mark searches for investigation points to restart at the last known position
   and notify running behaviors. */
void __fastcall actor_clear_bsp_locations(long actor_index);

/* Move the actor to another squad, or to the unassigned list for NONE. An actor that cannot
   activate waits on that list with its squad in intended_squad_index. */
void __fastcall actor_reassign_squad_membership(long actor_index, short squad_index);

/* Makes the actor forget an object that is deleted, such as its vehicle, the holder of its weapon or what
   blocks its path, and tells its behaviors and its command script. */
void __fastcall actor_on_object_deleted(long actor_index, long object_index);

/* Detach the actor from its unit or swarm and free the actor. The unit stays in the game.
   Counting a casualty preserves the squad's member count. If the character has the assault
   flag, it also adds to the casualty count used to decide when actors call out an assault. */
void __stdcall actor_release_and_unlink(long actor_index, bool count_casualty);

/* Returns the new actor index or NONE. Creation failure leaves the previous controller in place.
   Failure to place the new actor in the loaded part of the level leaves the unit without a controller.
   start_inactive selects inactive instead of intermediate activity. The squad can still wake the actor. */
long __stdcall actor_initialize_unit_controller(
	long character_index, long squad_index, long unit_index, bool start_inactive);

/* Create a controller for the unit or, when unit_index is NONE, a leader for the swarm.
   The unit follows the creation and placement rules above. A previous swarm leader
   detaches and stays alive. Return the new actor index or NONE on failure. */
long __stdcall actor_create_with_swarm_support(
	long character_index, long squad_index, long unit_index, long swarm_index, bool start_inactive);

#endif
