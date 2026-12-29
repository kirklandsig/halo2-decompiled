/* Creates a box query volume on the heap from its description. */

#ifndef PHYSLIB_BOX_VOLUME_FACTORY_H
#define PHYSLIB_BOX_VOLUME_FACTORY_H

class c_contact_query_bounds_volume;
struct c_contact_query_bounds_info;

/* Creates and returns a box query volume on the heap from info. Copies the filter and both corners.
   The list of overlapping bodies starts empty. */
c_contact_query_bounds_volume *__cdecl physlib_box_volume_create(c_contact_query_bounds_info const *info);

#endif
