/* The place of a transparent material in the order of drawing. Inlining is disabled to match the original's code. */

#ifndef RENDER_SORT_TYPE_H
#define RENDER_SORT_TYPE_H

/* Returns 0 for both material flags, 1 for compound alone, 2 for bit 1 alone and 3 for neither. */
long __fastcall render_sort_type_from_flags(bool is_compound, bool material_bit_1);

#endif
