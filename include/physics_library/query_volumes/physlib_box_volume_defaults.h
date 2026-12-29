/* Initializes the default description of a box query volume, with both corners at the origin. */

#ifndef PHYSLIB_BOX_VOLUME_DEFAULTS_H
#define PHYSLIB_BOX_VOLUME_DEFAULTS_H

/* Constructs a c_contact_query_bounds_info in the supplied storage with a zero filter,
   no shape and an empty property list. */
void __cdecl physlib_box_volume_initialize_description(void *memory);

#endif
