/* Visits a unit's riders and reads or changes individual parts of its state.
   These include aim, assignments received over the network, weapon ammunition,
   animation sounds, boost strength and how recently the other hand fired or failed to fire. */

#ifndef UNIT_ACCESSORS_H
#define UNIT_ACCESSORS_H

#include "base_definitions.h"

union vector3f;

/* The caller keeps this walk over a unit's riders. Each successful step sets the last three fields. */
struct s_object_child_iterator
{
	long root;
	long current; /* Root or variant child whose children are being visited. */
	long next; /* Next sibling to test, or NONE. */
	long parent_index;
	long child_index;
	short parent_seat_index; /* NONE for a unit attached outside a seat. */
};

/* Starts the rider walk at the root unit. A variant child is an object that its parent's
   model variant creates. The walk starts by climbing to the parent while the current
   object is a variant child and its parent is a biped or vehicle. */
void unit_rider_iterator_begin(s_object_child_iterator *iterator, long object_index);

/* Advances to the next rider and returns true when the iterator holds its index, parent and seat.
   Visits units attached to the root first, then those on each variant child unit. Returns false at the end. */
bool unit_rider_iterator_next(s_object_child_iterator *iterator);

/* Sets both desired directions without turning the unit immediately. */
void __fastcall unit_set_aim_and_look(long object_index, vector3f *direction);

/* Clears the last parent, seat, player and actor slot received for the unit over the network. */
void __stdcall unit_clear_replicated_assignments(long object_index);

/* Updates the ammunition of the weapon that a unit carries in slot, from 0 to 3. Skips an empty slot. battery_used
   is the fraction of the battery that is used and goes in without clamping. If the weapon has a magazine, the
   loaded and the reserve rounds are clamped, each between zero and its limit in the first magazine. */
void __fastcall unit_update_weapon_ammunition(
	long object_index, long loaded_rounds, long reserve_rounds, real battery_used, long slot);

/* Clears the sound tag from the unit's animation control if its sound layer uses the given tag.
   Called when that sound stops. */
void __fastcall unit_animation_clear_sound_trigger(long object_index, long sound_tag_index);

/* Returns the unit's current boost fraction. It rises from zero to one, then falls during recovery.
   Returns zero once only the cooldown remains. */
real __fastcall unit_get_boost_fraction(long object_index);

/* Returns the weight of the weapon's alternate spread and damage settings.
   Each hand starts its own timer when it fires or fails to fire.
   The weapon uses the other hand's timer. The weight is the time left on that timer
   divided by 0.3 seconds, clamped to [0, 1]. Returns one if either index is NONE. */
real __fastcall unit_weapon_get_barrel_blend(long object_index, long weapon_index);

#endif
