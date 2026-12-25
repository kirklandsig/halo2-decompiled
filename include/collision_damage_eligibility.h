/* Decides whether a collision may do damage: a biped in a melee lunge neither takes nor causes any. */

#ifndef COLLISION_DAMAGE_ELIGIBILITY_H
#define COLLISION_DAMAGE_ELIGIBILITY_H

long __fastcall collision_damage_object_is_eligible(long object_index);

/* Allows damage between two objects unless one of them is a biped in a melee lunge. */
long __fastcall collision_damage_pair_is_eligible(long object_index, long other_object_index);

#endif
