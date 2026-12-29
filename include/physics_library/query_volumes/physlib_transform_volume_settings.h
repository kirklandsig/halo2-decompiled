/* The default settings for a transform query volume inherit the identity transform from the placed shape
   description. */

#ifndef PHYSLIB_TRANSFORM_VOLUME_SETTINGS_H
#define PHYSLIB_TRANSFORM_VOLUME_SETTINGS_H

/* Constructs a c_contact_query_transform_info (placed_query_shape.h) in 96 bytes of caller-supplied storage.
   The shape and filter start at zero.
   Supply a shape before calling physlib_transform_volume_create. */
void __cdecl physlib_transform_volume_info_construct(void *memory);

#endif
