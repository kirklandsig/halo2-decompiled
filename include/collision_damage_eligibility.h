/* Tests whether an object can take collision damage or transfer it to another object.
   A biped in a melee lunge can do neither. */

#ifndef COLLISION_DAMAGE_ELIGIBILITY_H
#define COLLISION_DAMAGE_ELIGIBILITY_H

/* Returns true if the object can receive collision damage. Only a lunging biped returns false. */
long __fastcall collision_damage_object_is_eligible(long object_index);

/* Returns true if collision damage can pass between the two objects.
   Returns false if either object is a biped in a melee lunge. */
long __fastcall collision_damage_pair_is_eligible(long object_index, long other_object_index);

#endif
