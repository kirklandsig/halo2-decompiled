/* Attaches a creature of a swarm to the dead body that it has reached and is about to take over. */

#ifndef SWARM_BODY_ATTACHMENT_H
#define SWARM_BODY_ATTACHMENT_H

struct s_swarm_attachment_marker;
union vector3f;

/* Attaches the creature at the marker's node. */
bool __fastcall swarm_creature_attach_to_body(
	long creature_index, s_swarm_attachment_marker const *marker, vector3f const *approach_direction,
	long body_index);

#endif
