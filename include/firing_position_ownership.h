/* Firing positions as actors use them: what a reference to one stands for, where to arrive at it, and which
   actor has claimed it. */

#ifndef FIRING_POSITION_OWNERSHIP_H
#define FIRING_POSITION_OWNERSHIP_H

/* A firing position of the scenario or of a dynamic set (0x20 bytes). flags: 8 cluster_index is not known and
   has to be looked up, 0x10 at an edge that can give cover, 0x20 a perch, 0x40 an actor can stand
   there (a position with neither is in the air), 0x80 it faces straight up. */
struct s_firing_position_definition_view
{
	byte unknown00[0xe];
	word flags;
	short area_index;
	short cluster_index;
	byte unknown14[0x20 - 0x14];
};

s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference);
/* where a flying actor arrives at a position, and the way it faces there (firing_position_arrival.cpp) */
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *vector);
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *facing);

/* Makes the actor claim a position and remember the one it gives up. Returns the one it has claimed
   afterwards. other_actor_index is the present owner or NONE. unknown2 says that scratch holds a path search
   already made for the actor, and unknown3 makes it set out at once. */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index, byte *scratch, bool unknown2, bool unknown3);
/* Adds a position to the four that the actor remembers, unless it is among them. */
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown);

#endif
