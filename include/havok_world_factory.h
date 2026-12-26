/* The world class descriptor uses this factory to build a physics world from its settings. */

#ifndef HAVOK_WORLD_FACTORY_H
#define HAVOK_WORLD_FACTORY_H

enum { k_havok_world_version = 0x4f4c };

class c_havok_world;
struct s_havok_world_settings;

/* Return a new world built with the version the constructor expects (0x4f4c). */
c_havok_world *__cdecl havok_world_create_from_description(s_havok_world_settings const &description);

#endif
