/* The place of a transparent material in the order of drawing. */

#ifndef RENDER_SORT_TYPE_H
#define RENDER_SORT_TYPE_H

/* Returns the transparent draw order from the material's two lowest flags. The compound flag is bit 0
   and the second sort flag is bit 1. Both give 0, compound alone gives 1, the second alone gives 2
   and neither gives 3. Lower numbers draw first. */
long __fastcall render_sort_type_from_flags(bool is_compound, bool has_second_sort_flag);

#endif
