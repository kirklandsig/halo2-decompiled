#ifndef SIMULATION_AIM_TARGET_H
#define SIMULATION_AIM_TARGET_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The unit's local aim target at +0x1c8. Its object index maps to a simulation entity on the wire. */
struct s_object_relevance_source
{
	long object_index;
	long identifier;
	long controlling_player_index;
	point3f point;
	word flags; // Bit 1 marks a valid point.
	word unknown1a;
	real first;
	real second;
};
CHECK_SIZE(s_object_relevance_source, 0x24);
CHECK_OFFSET(s_object_relevance_source, object_index, 0x0);
CHECK_OFFSET(s_object_relevance_source, identifier, 0x4);
CHECK_OFFSET(s_object_relevance_source, controlling_player_index, 0x8);
CHECK_OFFSET(s_object_relevance_source, point, 0xc);
CHECK_OFFSET(s_object_relevance_source, flags, 0x18);
CHECK_OFFSET(s_object_relevance_source, first, 0x1c);
CHECK_OFFSET(s_object_relevance_source, second, 0x20);

/* A transmitted aim target identifies the simulation entity of the targeted object. */
struct s_aim_target_result
{
	real primary_strength;
	real secondary_strength;
	long entity_identifier;
	long marker_index;
};
CHECK_SIZE(s_aim_target_result, 0x10);
CHECK_OFFSET(s_aim_target_result, primary_strength, 0x0);
CHECK_OFFSET(s_aim_target_result, secondary_strength, 0x4);
CHECK_OFFSET(s_aim_target_result, entity_identifier, 0x8);
CHECK_OFFSET(s_aim_target_result, marker_index, 0xc);

void simulation_aim_target_to_entity(s_object_relevance_source *source, s_aim_target_result *result);
void simulation_aim_target_to_object(const s_aim_target_result *source, s_object_relevance_source *result);

#endif
