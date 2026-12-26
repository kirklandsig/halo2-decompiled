/* Havok creates a motion deactivator from saved motion limits and a cached squared radius. */

#ifndef HAVOK_DEACTIVATOR_FACTORY_H
#define HAVOK_DEACTIVATOR_FACTORY_H

class c_havok_motion_deactivator;
struct s_havok_deactivation_settings;

/* Start both motion histories from scratch, even when restoring saved limits. */
c_havok_motion_deactivator *__cdecl havok_deactivator_create(s_havok_deactivation_settings const *description);

#endif
