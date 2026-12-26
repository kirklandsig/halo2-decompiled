/* A player or actor aims at a local object. Control packets and weapon shots refer to its simulation entity. */

#ifndef SIMULATION_AIM_TARGET_H
#define SIMULATION_AIM_TARGET_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The unit and player action keep the aim point and both targeting weights together. */
struct s_object_relevance_source
{
	long object_index; /* NONE without a target */
	long identifier; /* Index in the target model's marker table, or NONE to aim at the object itself. */
	long controlling_player_index; /* player controlling the target, or NONE */
	point3f point; /* Aim point in world coordinates when bit 1 is set. */
	word flags; /* Bit 0 requires a target object, bit 1 marks a valid point and bit 2 on PC means tracking only. */
	word unknown1a;
	real first; /* primary aim strength, 0 to 1 */
	real second; /* secondary aim strength, 0 to 1 */
};
CHECK_SIZE(s_object_relevance_source, 0x24);
CHECK_OFFSET(s_object_relevance_source, object_index, 0x0);
CHECK_OFFSET(s_object_relevance_source, identifier, 0x4);
CHECK_OFFSET(s_object_relevance_source, controlling_player_index, 0x8);
CHECK_OFFSET(s_object_relevance_source, point, 0xc);
CHECK_OFFSET(s_object_relevance_source, flags, 0x18);
CHECK_OFFSET(s_object_relevance_source, first, 0x1c);
CHECK_OFFSET(s_object_relevance_source, second, 0x20);

/* A transmitted aim target identifies the simulation entity of the targeted object.
   Each strength from 0 to 1 takes four bits on the wire. An absent target decodes to
   two zero strengths and NONE for both indices. */
struct s_aim_target_result
{
	real primary_strength;
	real secondary_strength;
	long entity_identifier; /* NONE if absent */
	long marker_index; /* 0 to 31, or NONE */
};
CHECK_SIZE(s_aim_target_result, 0x10);
CHECK_OFFSET(s_aim_target_result, primary_strength, 0x0);
CHECK_OFFSET(s_aim_target_result, secondary_strength, 0x4);
CHECK_OFFSET(s_aim_target_result, entity_identifier, 0x8);
CHECK_OFFSET(s_aim_target_result, marker_index, 0xc);

/* Leaves result unchanged unless a strength is positive and the object has an entity.
   The host looks up an owned entity and a client looks up a received one. */
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_aim_target_result *result);

/* Updates the object, marker and strengths only if the entity resolves. The console requires
   a positive strength. On PC two zeros set the tracking flag and restore primary strength to one. */
void simulation_aim_target_to_object(const s_aim_target_result *source, s_object_relevance_source *result);

#endif
