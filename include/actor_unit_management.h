/* An actor controls a unit or a swarm, chooses weapons and keeps its ties to a squad and a team. */

#ifndef ACTOR_UNIT_MANAGEMENT_H
#define ACTOR_UNIT_MANAGEMENT_H

union point3f;
struct s_actor_object_sample;

/* Try the gunner's weapon holder first, then the actor's own unit. Return NONE if neither has a weapon. */
long __fastcall actor_find_active_weapon(long actor_index);

/* Returns the offhand weapon or NONE if the actor has none. */
long __fastcall actor_unit_offhand_weapon(long actor_index);

/* Requires an active non-melee weapon and a unit that permits firing. */
bool __fastcall actor_can_fire(long actor_index);

/* For units, predict the aim origin from the reference point, forward vector and offsets for mode.
   Other objects use their bounds center. */
void __fastcall actor_predict_aim_origin(
	long object_index, long mode, point3f const *reference, void const *forward, void const *offsets,
	point3f *position);

/* Stop and deactivate the unit while preserving its facing, aim and gaze. */
void __fastcall actor_neutralize_unit_controls(long unit_index);

/* Sample the object's world position and forward direction, the unit's head if applicable,
   and the velocity and location of the outermost parent. */
void __fastcall actor_sample_object_motion(long object_index, s_actor_object_sample *sample);

/* Choose randomly among the character's least used variants. Return the model variant
   override, or zero when the character has no usable variant. */
long __fastcall actor_choose_character_variant(long tag_index);

/* Sets the team of the actor and of its unit or swarm. */
void __fastcall actor_assign_allegiance(long actor_index, short team);

/* Give units neutral controls and reset swarm creatures' orientation.
   Mark active actors for reactivation. */
void __fastcall actor_on_ai_disabled(void);

/* Give up the current claim and notify the behaviors. Clear firing position goals and history,
   limiting those two changes to dynamic positions when dynamic_only is set. */
void __fastcall actor_release_position_claims(long actor_index, bool dynamic_only);

/* Clears a removed prop reference from the actor's targets, threats, hazards, goals, aim
   and gaze, then notifies the swarm and active behaviors. */
void __fastcall actor_on_prop_removed(long actor_index, long prop_ref_index);

/* Clear the actor's location and path, its props' locations and its mode 1 searches
   when leaving a structure BSP. Notify running behaviors. */
void __fastcall actor_clear_bsp_locations(long actor_index);

/* Move the actor to another squad, or to the unassigned list for NONE. An actor that cannot
   activate waits on that list with its intended squad in previous_squad_index. */
void __fastcall actor_reassign_squad_membership(long actor_index, short squad_index);

/* Makes the actor forget an object that is deleted, such as its vehicle, the holder of its weapon or what
   blocks its path, and tells its behaviors and its command script. */
void __fastcall actor_on_object_deleted(long actor_index, long object_index);

/* The actor's unit stays in the game. Counting a casualty preserves the squad's member count and updates the
   casualty count if the assault tracks this actor. */
void __stdcall actor_release_and_unlink(long actor_index, bool count_casualty);

/* Return the new actor index, or NONE if creation or placement in the loaded BSP fails.
   start_inactive delays activation. */
long __stdcall actor_initialize_unit_controller(
	long character_index, long squad_index, long unit_index, bool start_inactive);

/* Create a controller as above, using swarm_index when unit_index is NONE.
   Return the actor index or NONE. */
long __stdcall actor_create_with_swarm_support(
	long character_index, long squad_index, long unit_index, long swarm_index, bool start_inactive);

#endif
