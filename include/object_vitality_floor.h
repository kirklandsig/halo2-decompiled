/* Tests whether an object that is kept from dying has no health left, for scripts that ask this about an
   object or about AI actors. */

#ifndef OBJECT_VITALITY_FLOOR_H
#define OBJECT_VITALITY_FLOOR_H

/* Tests whether the object is kept from dying, by a script or by its model, and has no health left. Damage
   leaves such an object 0.0001 of its health, so 0.0002 or less counts as none. */
bool __fastcall object_is_at_vitality_floor(long object_index);

#endif
