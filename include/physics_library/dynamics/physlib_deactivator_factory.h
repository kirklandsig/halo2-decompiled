/* The physics library creates a motion deactivator from saved motion limits and a cached squared radius. */

#ifndef PHYSLIB_DEACTIVATOR_FACTORY_H
#define PHYSLIB_DEACTIVATOR_FACTORY_H

class c_physlib_motion_deactivator;
struct s_physlib_deactivation_settings;

/* Allocate and return a motion deactivator from description. It restores the limits and squared radius
   without measuring the shape again. The first strict and relaxed sleep tests each save a fresh reference pose. */
c_physlib_motion_deactivator *__cdecl physlib_deactivator_create(s_physlib_deactivation_settings const *description);

#endif
