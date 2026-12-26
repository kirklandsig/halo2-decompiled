/* Adding a creature to a swarm and sorting transparent materials for drawing. */

#ifndef SWARM_ADD_CREATURE_H
#define SWARM_ADD_CREATURE_H

/* Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
   Returns false unless the creature has swarm AI data with swarm_handle set to NONE. */
bool __fastcall swarm_add_creature(long swarm_index, long object_index);

/* Returns 0 for both material flags, 1 for compound alone, 2 for bit 1 alone and 3 for neither. */
long __fastcall render_sort_type_from_flags(bool is_compound, bool material_bit_1);

#endif
