/* A new hull description starts with the shared convex radius and empty vertex and plane arrays. */

#ifndef HAVOK_HULL_DESCRIPTION_DEFAULTS_H
#define HAVOK_HULL_DESCRIPTION_DEFAULTS_H

/* This callback constructs the description in memory supplied by the caller. */
void __cdecl havok_hull_type_init_description(void *memory);

#endif
