/* Clears an object's named script blends, including on deletion. The separate shield damage fade is untouched. */

#ifndef OBJECT_VALUE_FADES_H
#define OBJECT_VALUE_FADES_H

/* Frees the object's slots and clears its blend flag. Skips NONE and objects without the flag. */
void __fastcall object_interpolated_values_clear_all(long object_index);

#endif
