/* Creates the group of creatures that a single swarm actor controls at a spawn location. */

#ifndef SWARM_PLACEMENT_H
#define SWARM_PLACEMENT_H

struct s_swarm_placement;

/* Requires the swarm flag in the character's general settings and a creature definition. Tries the
   requested number of spawns, or ten for a nonpositive count. Returns the swarm handle if at least
   one creature joins, otherwise NONE. */
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement);

#endif
