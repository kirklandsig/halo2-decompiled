/* The rigid body's type descriptor uses physlib_rigid_body_create as its creation callback
   in g_physlib_rigid_body_callback_table in physlib_class_descriptors.cpp. */

#ifndef PHYSLIB_BODY_DESCRIPTOR_FACTORY_H
#define PHYSLIB_BODY_DESCRIPTOR_FACTORY_H

class c_physlib_rigid_body;
struct s_physlib_body_description;

/* Returns a new body that retains the supplied shape, if any. Fixed bodies skip the velocity, mass,
   inertia, center of mass, damping and deactivator settings. */
c_physlib_rigid_body *__cdecl physlib_rigid_body_create(const s_physlib_body_description *description);

#endif
