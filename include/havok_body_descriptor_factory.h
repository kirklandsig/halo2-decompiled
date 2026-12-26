/* Creating a rigid body from its description. */

#ifndef HAVOK_BODY_DESCRIPTOR_FACTORY_H
#define HAVOK_BODY_DESCRIPTOR_FACTORY_H

class c_havok_rigid_body;
struct s_havok_body_description;

/* Allocates a body and builds its motion from the supplied settings. */
c_havok_rigid_body *__cdecl havok_rigid_body_create(const s_havok_body_description *description);

#endif
