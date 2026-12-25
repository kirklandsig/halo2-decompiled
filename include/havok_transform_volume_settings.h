/* The default settings for a transform query volume inherit the identity transform from the placed shape
   description. */

#ifndef HAVOK_TRANSFORM_VOLUME_SETTINGS_H
#define HAVOK_TRANSFORM_VOLUME_SETTINGS_H

/* The type descriptor calls this to initialize settings in storage supplied by the caller. */
void __cdecl havok_transform_volume_info_construct(void *memory);

#endif
