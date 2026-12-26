/* Damage saves the pose and velocities while rebuilding bodies or breaking off pieces. */

#ifndef HAVOK_NODE_STATES_H
#define HAVOK_NODE_STATES_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_havok_component;

#define k_maximum_saved_nodes 64

/* The first model body in each simulated body selects its bit in valid and its saved motion. */
struct s_havok_node_states
{
	dword valid[k_maximum_saved_nodes / 32];
	transform4x3f matrices[k_maximum_saved_nodes];
	vector3f linear_velocities[k_maximum_saved_nodes];
	vector3f angular_velocities[k_maximum_saved_nodes];
};

CHECK_SIZE(s_havok_node_states, 0x1308);

void __fastcall havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states);
void __fastcall havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states);

#endif
