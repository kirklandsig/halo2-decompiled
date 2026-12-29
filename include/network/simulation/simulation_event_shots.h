/* Reports weapon fire and projectile impacts to the other machines of a distributed game. A shot can carry
   both the projectile's position relative to an object it hit at once and a separate lock target.
   Only the host reports impacts. */

#ifndef SIMULATION_EVENT_SHOTS_H
#define SIMULATION_EVENT_SHOTS_H

#include "simulation_aim_target.h"

/* Widths in bits of fields that projectiles, shots and impacts send. Projectile creation uses the first two
   for the firing player and guidance marker. A shot also uses k_projectile_target_marker_bits for the marker
   of its lock target. Relative aim points and object impacts use k_impact_node_bits for the struck node.
   k_impact_position_bits is the width of each coordinate of a position. */
enum
{
	k_firing_player_bits = 4,
	k_projectile_target_marker_bits = 5,
	k_impact_node_bits = 8,
	k_impact_material_bits = 16,
	k_impact_position_bits = 12
};

/* What the event for a projectile impact carries. A world impact ends after the material and its padding.
   An object impact adds an effect flag and the struck node. The encoder writes the node before the flag.
   It uses a vector and an unsigned node, while playback of an object impact uses a point and a signed node.
   A node of NONE arrives as 255. */
struct s_projectile_impact_payload
{
	long definition_index;
	real effect_strength; /* Effect scale from impact angle or damage, 0 to 1. Defaults to 1. */
	real remaining_target_vitality; /* Remaining target vitality, 0 to 1. Defaults to 0. */
	vector3f direction;
	vector3f position; /* world point of impact */
	vector3f normal;
	word material_index;
	byte padding_after_material[2];
	bool use_attached_effect;
	dword node_index;
};
CHECK_OFFSET(s_projectile_impact_payload, use_attached_effect, 0x34);
CHECK_OFFSET(s_projectile_impact_payload, node_index, 0x38);
CHECK_SIZE(s_projectile_impact_payload, 0x3c);

/* What the event for a shot carries: which weapon and barrel fired, where the shot went and what it was aimed at.
   The event also names up to two entities outside this record. The first is the carrier (slot 0 to 3)
   or a loose weapon (slot NONE). The second is the replicated object recorded for a hit on the first move, or NONE.
   Only _weapon_projectile_local_with_event records such a hit, and it needs a valid node.
   Only with that entity does playback use the point, which is relative to the struck node.
   The unit's aim target and the weapon's lock are independent. */
struct s_weapon_fire_event_data
{
	long slot; /* inventory slot of a carried weapon, 0 to 3, or NONE for a loose one */
	long definition_index;
	long barrel; /* 0 or 1 */
	bool has_relative_aim_point;
	byte padding_before_node;
	short node; /* on the target, only with a relative point */
	union
	{
		point3f point; /* where the projectile was after its first move, possibly after a bounce */
		real position[sizeof(point3f) / sizeof(real)];
	};
	vector3f direction;
	s_entity_aim_target aim_target; /* On PC, a target from the gunner or carrier with both strengths zero is for tracking only. */
	bool has_lock_target;
	byte padding_before_target_entity[3];
	long target_entity_index;
	long target_marker_index; /* With a lock, the receiver reads 0 to 31. A sender's NONE decodes as 31. */
};
CHECK_SIZE(s_weapon_fire_event_data, 0x44);
CHECK_OFFSET(s_weapon_fire_event_data, has_relative_aim_point, 0xc);
CHECK_OFFSET(s_weapon_fire_event_data, point, 0x10);
CHECK_OFFSET(s_weapon_fire_event_data, aim_target, 0x28);
CHECK_OFFSET(s_weapon_fire_event_data, has_lock_target, 0x38);
CHECK_OFFSET(s_weapon_fire_event_data, target_entity_index, 0x3c);
CHECK_OFFSET(s_weapon_fire_event_data, target_marker_index, 0x40);

struct s_collision_test_result;

/* Reports a shot from the host or the controlling player's client. A carried weapon needs an inventory slot.
   A barrel in _weapon_projectile_local mode fires from trigger controls alone and sends no shot event.
   The host must own the source entity and skips the player's machine if known. A client needs a received
   source entity and a local player. target_index is an object that the projectile hit in its first move, or NONE.
   With such an object, point is the projectile's position after that move, relative to the struck node.
   When target_index is NONE, the sender ignores node_index and point. */
void __fastcall simulation_event_send_weapon_fire(
	long weapon_index, long barrel_index, long target_index, long node_index, point3f const *point);

/* Reports a projectile impact from the host if the projectile has an entity.
   A target without an entity gets a world impact with no node or effect flag.
   If the target has an entity the host does not own, no event is sent. */
void __fastcall simulation_event_send_projectile_impact(
	long projectile_index, vector3f const *direction, s_collision_test_result const *collision, bool use_attached_effect,
	real effect_strength, real remaining_target_vitality);

#endif
