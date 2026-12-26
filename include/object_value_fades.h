/* Clears all script blends on an object, including when the object is deleted. */

#ifndef OBJECT_VALUE_FADES_H
#define OBJECT_VALUE_FADES_H

/* Frees the object's slots and clears its blend flag. Skips NONE and objects without the flag. */
void __fastcall object_interpolated_values_clear_all(long object_index);

#endif
