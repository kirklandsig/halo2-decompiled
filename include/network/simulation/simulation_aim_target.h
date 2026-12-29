/* A player or actor aims at a local object. Control packets and weapon shots name it by its simulation entity,
   which means the same object on every machine. The two functions here convert between both forms. */

#ifndef SIMULATION_AIM_TARGET_H
#define SIMULATION_AIM_TARGET_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* An aim target that names a local object, as a unit or an action holds it. Simulation reads the aim flags as
   an unsigned word. The unit view in unit_aim_target.h uses a signed short for the same bits.
   The strengths are aim assist scores, primary for the main hand's weapon and secondary for the offhand's.
   When aim assist blends a shot toward the target, a higher score gives the target more weight.
   A stored aim point in distributed play and tracking-only shots on PC skip this blend. */
struct s_object_aim_target
{
	long target_object_index; /* NONE without a target */
	long target_marker_index; /* Index in the model's array of s_model_target, or NONE to aim at the object itself. */
	long aimed_player_index; /* player controlling the target, or NONE */
	point3f target_point; /* Aim point in world coordinates when bit 1 is set. */
	/* The names of bits 0 and 1 are in player_action.h. Bit 0 requires a target object (k_aim_requires_target).
	   Bit 1 marks a valid point (k_aim_target_has_point_flag). Bit 2 exists only
	   on PC: the target serves only shots that track it (k_aim_tracking_only). */
	word aim_flags;
	word unknown1a;
	real primary_aim_strength; /* 0 to 1 */
	real secondary_aim_strength; /* 0 to 1 */
};
CHECK_SIZE(s_object_aim_target, 0x24);
CHECK_OFFSET(s_object_aim_target, target_object_index, 0x0);
CHECK_OFFSET(s_object_aim_target, target_marker_index, 0x4);
CHECK_OFFSET(s_object_aim_target, aimed_player_index, 0x8);
CHECK_OFFSET(s_object_aim_target, target_point, 0xc);
CHECK_OFFSET(s_object_aim_target, aim_flags, 0x18);
CHECK_OFFSET(s_object_aim_target, primary_aim_strength, 0x1c);
CHECK_OFFSET(s_object_aim_target, secondary_aim_strength, 0x20);

/* A transmitted aim target identifies the simulation entity of the targeted object.
   Each strength from 0 to 1 takes four bits on the wire. An absent target decodes to
   two zero strengths and NONE for both indices. */
struct s_entity_aim_target
{
	real primary_strength;
	real secondary_strength;
	long entity_identifier; /* NONE if absent */
	long marker_index; /* 0 to 31, or NONE */
};
CHECK_SIZE(s_entity_aim_target, 0x10);
CHECK_OFFSET(s_entity_aim_target, primary_strength, 0x0);
CHECK_OFFSET(s_entity_aim_target, secondary_strength, 0x4);
CHECK_OFFSET(s_entity_aim_target, entity_identifier, 0x8);
CHECK_OFFSET(s_entity_aim_target, marker_index, 0xc);

/* Copies an aim target for sending: the marker, both strengths and the entity in place of the object.
   Leaves result unchanged unless a strength is positive and the object has an entity.
   The host looks up an owned entity and a client looks up a received one. */
void simulation_aim_target_to_entity(s_object_aim_target *source, s_entity_aim_target *result);

/* Copies a received aim target back, with the local object in place of the entity.
   Leaves result unchanged unless the entity has a local object. The console also requires
   a positive strength. On PC two zeros set the tracking flag and restore primary strength to one. */
void simulation_aim_target_to_object(const s_entity_aim_target *source, s_object_aim_target *result);

#endif
