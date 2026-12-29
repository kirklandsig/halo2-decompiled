/* The type descriptor uses this factory to create a query volume from a shape and its transform. */

#ifndef PHYSLIB_TRANSFORM_VOLUME_FACTORY_H
#define PHYSLIB_TRANSFORM_VOLUME_FACTORY_H

class c_contact_query_transform_volume;
struct c_contact_query_transform_info;

/* Returns a new query volume that retains the supplied shape and starts outside the physics world.
   The caller must supply a shape in info. */
c_contact_query_transform_volume *__cdecl physlib_transform_volume_create(
	c_contact_query_transform_info const *info);

#endif
