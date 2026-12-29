/* The world class descriptor uses this factory to build a physics world from its settings. */

#ifndef PHYSLIB_WORLD_FACTORY_H
#define PHYSLIB_WORLD_FACTORY_H

enum { k_physlib_world_version = 0x4f4c };

class c_physlib_world;
struct s_physlib_world_settings;

/* Return a new world built with the version the constructor expects (0x4f4c). */
c_physlib_world *__cdecl physlib_world_create_from_description(s_physlib_world_settings const &description);

#endif
