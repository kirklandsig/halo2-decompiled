/* Attaches a creature of a swarm to the dead body that it has reached and is about to take over. */

#ifndef SWARM_BODY_ATTACHMENT_H
#define SWARM_BODY_ATTACHMENT_H

struct s_object_marker;
union vector3f;

/* Moves the creature to the marker on the body, tries to attach it to the marker's node and requests the takeover
   animation for a swarm creature. The marker's forward axis becomes up. The creature faces along the approach
   projected onto the plane perpendicular to that axis. If the projection fails, it keeps its facing.
   object_link_to_parent_node can refuse the attachment. Returns true even then. */
bool __fastcall swarm_creature_attach_to_body(
	long creature_index, s_object_marker const *marker, vector3f const *approach_direction,
	long body_index);

#endif
