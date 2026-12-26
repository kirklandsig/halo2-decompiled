/* The default settings for a transform query volume inherit the identity transform from the placed shape
   description. */

#ifndef HAVOK_TRANSFORM_VOLUME_SETTINGS_H
#define HAVOK_TRANSFORM_VOLUME_SETTINGS_H

/* Initializes 96 bytes of caller-supplied storage. The shape and filter start at zero.
   Supply a shape before calling havok_transform_volume_create. */
void __cdecl havok_transform_volume_info_construct(void *memory);

#endif
