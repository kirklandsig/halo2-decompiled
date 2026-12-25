/* What ties an actor to the things it controls: its weapon, its unit or swarm, its squad and its team. */

#ifndef ACTOR_UNIT_MANAGEMENT_H
#define ACTOR_UNIT_MANAGEMENT_H

union point3f;
struct s_actor_object_sample;

/* The weapon the actor fights with: for a gunner the current weapon of weapon_holder_index; for others, or
   when that has none, the current weapon of the actor's own unit. NONE if there is no such weapon. */
long __fastcall actor_find_active_weapon(long actor_index);

/* The second weapon of the actor's unit, whose slot is at +0x213, behind that of the current weapon. NONE
   without a unit or without such a weapon. */
long __fastcall actor_unit_offhand_weapon(long actor_index);

/* Tells whether the actor has a weapon that fires: not a melee weapon, and firing is not forbidden to its
   unit (mask 0x02 in attack_restrictions). */
bool __fastcall actor_can_fire(long actor_index);

/* Predicts where a biped or vehicle (types 0 and 1) would look or fire from. For other objects it gives
   their position. For units, unknown0 supplies the forward vector and unknown1 supplies the offsets. */
void __fastcall actor_predict_aim_origin(
	long object_index, long mode, point3f const *reference, void const *unknown0, void const *unknown1,
	point3f *position);

/* Lets the unit stand still: it gets neutral controls that keep its facing, aiming and looking directions,
   and is no longer active. */
void __fastcall actor_neutralize_unit_controls(long unit_index);

void __fastcall actor_sample_object_motion(long object_index, s_actor_object_sample *sample);

/* Chooses the variant for a new unit of a character: the one that the fewest of its actors have now, at
   random among equals. Returns the value of the entry, or 0 when the character has no usable variant. */
long __fastcall actor_choose_character_variant(long tag_index);

/* Sets the team of the actor and of its unit or swarm. */
void __fastcall actor_assign_allegiance(long actor_index, short team);

/* Stops all active actors when the ai is switched off: units get neutral controls, and the creatures of
   swarms have their orientation reset. The actors are marked for reactivation. */
void __fastcall actor_on_ai_disabled(void);

/* Gives up the actor's firing position, a movement goal that is a firing position (types 4 to 6) and the
   last four positions, and tells the behaviors. */
void __fastcall actor_release_position_claims(long actor_index, bool conditional);

/* Here object_index is a prop reference. Clears it from the actor's targets, threats, hazards, goals, aim
   and gaze, then notifies the swarm and active behaviors. */
void __fastcall actor_on_prop_removed(long actor_index, long object_index);

/* Drops everything that belongs to a structure bsp: the actor's location and path, the locations of its
   props and its searches of mode 1, and tells the behaviors. */
void __fastcall actor_clear_bsp_locations(long actor_index);

/* Moves the actor to another squad, or to the unassigned list for a squad_index of -1. An actor that
   cannot be active now also goes to that list; +0x34 keeps the squad it is to join later. */
void __fastcall actor_reassign_squad_membership(long actor_index, short squad_index);

/* Makes the actor forget an object that is deleted, such as its vehicle, the holder of its weapon or what
   blocks its path, and tells its behaviors and its command script. */
void __fastcall actor_on_object_deleted(long actor_index, long object_index);

/* The actor's unit stays in the game. A true value preserves the squad's member count and records a
   casualty if the assault tracks this actor. */
void __stdcall actor_release_and_unlink(long actor_index, bool value);

/* Creates an actor of the character entry_index for a unit and returns its index. */
long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag);

/* Does the same as actor_initialize_unit_controller for a unit or, when unit_index is -1, for the swarm
   perception_index. */
long __stdcall actor_create_with_swarm_support(
	long entry_index, long squad_index, long unit_index, long perception_index, bool flag);

#endif
