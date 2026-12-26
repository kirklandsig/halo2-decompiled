/* Default settings for a rigid body before it gets a shape and motion. */

#ifndef HAVOK_BODY_DESCRIPTION_AND_DESTRUCTION_H
#define HAVOK_BODY_DESCRIPTION_AND_DESTRUCTION_H

/* Construct a rigid body description in 0xc0 bytes of caller storage. The body starts at rest at the
   origin with unit mass, identity rotation and inertia, and no shape. */
void __cdecl havok_body_description_initialize(void *memory);

#endif
