#ifndef FIRING_POSITION_OWNERSHIP_H
#define FIRING_POSITION_OWNERSHIP_H

/* what a reference names (0x20 bytes) */
struct s_firing_position_definition_view
{
	byte unknown00[0xe];
	word flags;
	short area_index;
	short cluster_index;
	byte unknown14[0x20 - 0x14];
};

s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference);
/* firing_position_arrival.cpp: where a reference stands, and the way it faces */
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *vector);
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *facing);

/* makes reference the one the actor follows (actor +0x418), remembering the
   one it gave up; returns the one it follows afterwards */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index, byte *scratch, bool unknown2, bool unknown3);
/* adds reference to the actor's history (actor +0x400) unless it is there */
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown);

#endif
