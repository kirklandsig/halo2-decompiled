/* Creates the group of creatures that a single swarm actor controls at a spawn location. */

#ifndef SWARM_PLACEMENT_H
#define SWARM_PLACEMENT_H

struct s_swarm_placement;

/* Requires flag 0x1 in the character's general settings and a creature definition. Tries the requested
   number of spawns, or 10 for a nonpositive count. Keeps the swarm if even one creature joins and
   returns NONE otherwise. */
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement);

#endif
