/* The rigid body's type descriptor uses havok_rigid_body_create as its creation callback
   in g_havok_rigid_body_callback_table in havok_class_descriptors.cpp. */

#ifndef HAVOK_BODY_DESCRIPTOR_FACTORY_H
#define HAVOK_BODY_DESCRIPTOR_FACTORY_H

class c_havok_rigid_body;
struct s_havok_body_description;

/* Returns a new body that retains the supplied shape, if any. Fixed bodies skip the velocity, mass,
   inertia, center of mass, damping and deactivator settings. */
c_havok_rigid_body *__cdecl havok_rigid_body_create(const s_havok_body_description *description);

#endif
