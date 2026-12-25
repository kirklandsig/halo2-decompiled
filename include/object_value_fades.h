/* Object values that scripts change: clears the named values that a script blends on an object, one or all
   of them, and starts the fade of an object's recent shield damage toward a value. */

#ifndef OBJECT_VALUE_FADES_H
#define OBJECT_VALUE_FADES_H

/* Stops blending all the object's named values. Also called when the object is deleted. */
void __fastcall object_interpolated_values_clear_all(long object_index);

#endif
