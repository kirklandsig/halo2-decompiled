/* Havok creates a motion deactivator from saved motion limits and a cached squared radius. */

#ifndef HAVOK_DEACTIVATOR_FACTORY_H
#define HAVOK_DEACTIVATOR_FACTORY_H

class c_havok_motion_deactivator;
struct s_havok_deactivation_settings;

/* Allocate and return a motion deactivator from description. It restores the limits and squared radius
   without measuring the shape again. The first strict and relaxed sleep tests each save a fresh reference pose. */
c_havok_motion_deactivator *__cdecl havok_deactivator_create(s_havok_deactivation_settings const *description);

#endif
