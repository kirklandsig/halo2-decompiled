/* Scripts test whether damage has brought an object or an AI actor's unit (a biped or vehicle) down to its protected
   minimum vitality. */

#ifndef OBJECT_VITALITY_FLOOR_H
#define OBJECT_VITALITY_FLOOR_H

/* True when a script or the model prevents death and body vitality is at most 0.0002.
   Damage can leave a protected object with 0.0001 vitality. NONE returns false. */
bool __fastcall object_is_at_vitality_floor(long object_index);

#endif
