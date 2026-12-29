/* Manage an actor's control of a unit or swarm, its weapons, its team and its squad membership.
   Sample an object's motion and predict where it aims from.
   These functions also free actors and clear references to known objects (props), deleted objects
   and parts of the level that go away. */

#ifndef ACTOR_UNIT_MANAGEMENT_H
#define ACTOR_UNIT_MANAGEMENT_H

#include "aim_origin_modes.h"

union point3f;
struct s_actor_perception_origin;

/* Return the object index of the actor's active weapon.
   Try the gunner's weapon holder first, then the actor's own unit.
   Return NONE if neither has a weapon in its current slot. */
long __fastcall actor_find_active_weapon(long actor_index);

/* Return the offhand weapon index on the actor's own unit, or NONE if absent. */
long __fastcall actor_unit_offhand_weapon(long actor_index);

/* Returns true if the actor has an active non-melee weapon and its own unit, if any, permits firing.
   A gunner can use a weapon holder even without a unit of its own. */
bool __fastcall actor_can_fire(long actor_index);

/* Writes the point from which the object would aim if it stood at reference. mode is an e_aim_origin_mode.
   For a living biped without a parent it chooses:
     _aim_origin_current: its current eyes. This mode ignores reference. During a fast crouching lunge it uses
        standing eye height.
     _aim_origin_standing: its eyes when standing at reference.
     _aim_origin_crouching: its eyes when crouching at reference.
     _aim_origin_weapon_offset: reference plus three offsets along forward, horizontal left and vertical up. Pass
        forward as a vector3f and the offsets as reals in that order. Only this case reads them.
   Any other unit keeps its pose. The function takes its eyes, its head (standing and crouching alike) or its first
   weapon barrel, falling back to the head. It moves that point by the displacement from the
   unit's world position to reference. A mounted biped measures from the vehicle's ground position
   when available.
   Other objects use their bounds center and ignore mode and reference. */
void __fastcall actor_predict_aim_origin(
	long object_index, long mode, point3f const *reference, void const *forward, void const *offsets,
	point3f *position);

/* Give the unit neutral controls while preserving its facing, aim and gaze. Request deactivation.
   A living unit stays active if it has an actor, a slot in the simulation's actor table or a player. */
void __fastcall actor_neutralize_unit_controls(long unit_index);

/* Sample the object's world position, stored forward direction and sight point.
   An attached object's forward direction is relative to its parent node.
   Use the unit's head marker, possibly inherited, or its own first node if missing.
   Other objects use their world position for sight.
   Take velocity and location from the outermost parent. */
void __fastcall actor_sample_object_motion(long object_index, s_actor_perception_origin *sample);

/* Return a model variant override for the character, or zero if none is available.
   Return a single override directly. Otherwise choose at random among the nonzero overrides
   with the lowest counts for variant indices 0 through 63. Count this character's units,
   including sleeping actors' units. Counts are signed bytes and wrap from 127 to -128.
   With inactive AI, all counts are zero. */
long __fastcall actor_choose_character_variant(long character_index);

/* Set the team of the actor and its unit or swarm creatures.
   A swarm actor needs a swarm. Stop at the first creature without swarm AI data. */
void __fastcall actor_assign_allegiance(long actor_index, short team);

/* Neutralize awake actors' controls when AI is switched off. Swarm creatures keep
   their facing and ignore input. Mark actors for reactivation without putting them to sleep. */
void __fastcall actor_on_ai_disabled(void);

/* Give up the current claim and notify the behaviors. Clear firing position goals and history.
   When dynamic_only is set, clear only goals and history entries for positions created around
   an object while the game runs. */
void __fastcall actor_release_position_claims(long actor_index, bool dynamic_only);

/* Clear a prop reference from the actor's targets, threats, hazards, surprises, direction override,
   idle aim and idle gaze.
   Keep direction types and the stored reference of a canceled prop goal.
   Notify the swarm and running behaviors. This function does not free the reference.
   The caller frees it or marks it unnoticed. */
void __fastcall actor_on_prop_reference_removed(long actor_index, long prop_ref_index);

/* Clear the movement goal, path and locations of the actor, its swarm and its observations.
   Notify behaviors and restart investigation searches at the last known position on the next search.
   If the actor can activate, the caller updates locations for the loaded level section (BSP). */
void __fastcall actor_clear_bsp_locations(long actor_index);

/* Release firing positions and, while AI is active, move the actor to the requested squad
   or the unassigned list for NONE. An actor that cannot activate waits on that list
   with the request in intended_squad_index. */
void __fastcall actor_reassign_squad_membership(long actor_index, short squad_index);

/* Clear links to a deleted object, notify behaviors and clear matching targets in queued scripts.
   Losing a follow target also disables the script's aim and gaze even if they point elsewhere. */
void __fastcall actor_on_object_deleted(long actor_index, long object_index);

/* Free the actor but keep its unit or swarm. Counting a casualty preserves the squad's
   member count and, for characters with the assault flag, adds to the casualty count
   used to decide when actors call out an assault. */
void __stdcall actor_release_and_unlink(long actor_index, bool count_casualty);

/* Create an actor that controls the unit. Return its index or NONE.
   The character must not have the swarm flag. If no actor can be created, the unit keeps its old one.
   If the unit has no cluster (region), the new actor is freed and the unit is left without one,
   but team assignments stand. An attached unit takes its cluster from its outermost parent.
   start_inactive selects inactive instead of intermediate activity. The squad can still wake the actor.
   It skips behavior ticks while its activity is inactive. */
long __stdcall actor_initialize_unit_controller(
	long character_index, long squad_index, long unit_index, bool start_inactive);

/* Create an actor that controls a unit as above or, for unit_index NONE, leads a swarm.
   Return its index or NONE. A swarm needs a swarm character and a creature.
   If no actor can be created, the swarm keeps its old leader. Otherwise the old leader is detached
   without being freed. The first creature takes its cluster from its outermost parent if attached.
   If the sampled cluster is NONE, the new actor is freed and the swarm is left without a leader. */
long __stdcall actor_create_with_swarm_support(
	long character_index, long squad_index, long unit_index, long swarm_index, bool start_inactive);

#endif
