/* Damage to armor, shields and body vitality from a hit or blast. */

#ifndef DAMAGE_H
#define DAMAGE_H

#include "base_definitions.h"

struct s_damage_event;
struct s_damage_owner;
struct s_damage_report;
union vector3f;

/* Multiplies the factors of the damage table for both damage groups against both armor types. A pair that
   the table does not have counts as 1. */
real __fastcall damage_get_armor_multiplier(long group_a, long group_b, long armor_a, long armor_b);

void __fastcall object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);
void __fastcall damage_event_initialize(s_damage_event *data, long definition_index);

/* Heals a damaged body completely, unless it is depleted, and returns whether it did. */
bool __fastcall object_heal(long object_index);

/* Starts to charge a shield to three times its normal strength (object_advance_timers does the rest). */
bool __fastcall object_start_shield_overcharge(long object_index);

/* Gets who is responsible for what an object does: the driver of a vehicle, the unit itself if an actor or
   a player controls it, and else the owner noted in the object. */
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);

/* Marks a shield as depleted and plays the effect for it, once. State flag 2 of the object's regions,
   which is set here, can change how they look. */
void __fastcall object_mark_shield_depleted(long object_index);

/* Marks body and shield depleted. */
void __stdcall object_mark_body_depleted(
	long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown);

/* Destroys an object for good: depletes its body, destroys the regions marked for it, lets a biped spawn
   its characters, tells the attached objects and deletes the object. */
void __stdcall damage_destroy_object(long object_index);

/* Searches for up to 64 targets, including players in the wider feedback radius. */
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);

/* Gets the material of a part of an object's model by the part's index, or no material if the object has
   no model. */
short *__fastcall object_lookup_model_material(long object_index, long region_index, short *material);

/* Kills an object with the default damage of the game globals, unless its body is depleted already. owner
   may be null. a leaves out the reaction and b the score; c sets event flag 0x800, which the damage
   code does not read. */
void __fastcall damage_apply_default_kill(
	long object_index, s_damage_owner const *owner, bool a, bool b, bool c);

/* Records recent damage, applies impulses, scores deaths, triggers unit reactions and sends the report. */
void __fastcall damage_apply_aftermath(s_damage_report const *report, long object_index);

/* Direct hits visit carriers from the root down, passing on the remaining damage. */
void __stdcall damage_apply_to_object(
	s_damage_event *data, long object_index, short node_index, short hit_region_index,
	short region_entry_index, vector3f const *impact_normal);

/* Makes the objects of an object list, and the attached objects of their model variants, invulnerable or
   lets them take damage again. */
void __fastcall object_list_set_damage_enabled(long list_index, bool can_take_damage);

/* Damages the region of a name, for scripts. damage is a share of the region's vitality. */
void __fastcall damage_apply_to_named_region(long object_index, long region_name, real damage);

/* Replays a death reported by the host using the default kill tag. */
void __fastcall damage_force_object_death(long object_index);

/* Whether damage has broken a constraint of an object's physics model. key_a is the kind of the constraint
   and key_b its index among those of its kind. */
bool __fastcall damage_constraint_is_broken(long object_index, long key_a, long key_b);

/* The same for a constraint that is loosened: it no longer makes one rigid body of the parts that it
   joins. */
bool __fastcall damage_constraint_is_loosened(long object_index, long key_a, long key_b);

/* Clears an object's damage flags and restores those of its regions that can be. The vitality stays as it
   is, and a network client does nothing. */
void __fastcall object_restore_damage_state(long object_index);

/* When a living unit leaves and no biped remains, cancel the vehicle's deferred death and raise its body
   vitality to at least 0.25. Only the departing unit's region damage levels are cleared. */
void __fastcall damage_on_vehicle_exit(long object_index, long vehicle_index);

/* Carries out what the host of a network game reports about a stage of a region: with mode 1 only the
   effect that plays during its delay, else its destruction. */
void __fastcall damage_apply_remote_permutation(
	long region_index, long object_index, long permutation_index, long mode);

/* Advances delayed stages, kill requests, recharge and damage decay by one tick. */
bool __fastcall object_advance_timers(long object_index);

/* Applies section_mask_a to break constraints and section_mask_b to loosen them, then rebuilds physics. */
void __stdcall damage_apply_constraint_changes(long object_index, short section_mask_a, short section_mask_b);

extern s_damage_owner const *g_damage_owner_none;

#endif
