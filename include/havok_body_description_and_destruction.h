/* Fills a rigid body description with its default settings. The source file of the same name also holds
   the destructor of c_havok_rigid_body, which havok_body_motion_entity.h declares. */

#ifndef HAVOK_BODY_DESCRIPTION_AND_DESTRUCTION_H
#define HAVOK_BODY_DESCRIPTION_AND_DESTRUCTION_H

/* Construct a rigid body description in 0xc0 bytes of caller storage. The body starts at rest at the
   origin with unit mass, identity rotation and inertia, and no shape. */
void __cdecl havok_body_description_initialize(void *memory);

#endif
