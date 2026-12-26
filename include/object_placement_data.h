#ifndef OBJECT_PLACEMENT_DATA_H
#define OBJECT_PLACEMENT_DATA_H

#include "base_definitions.h"
#include "effect_owner.h"
#include "object_queries.h"
#include "placement_identifier.h"
#include "layout_checks.h"

// A grenade placed in a hand can start outside the map's clusters.
enum { k_placement_allow_no_cluster = 4 };

struct s_object_placement_data
{
	long tag_index;
	union
	{
		s_placement_identifier identifier;
		struct
		{
			long unique_id;
			union
			{
				long origin_bsp_type_source;
				struct
				{
					byte unknown08[3];
					byte source;
				};
			};
		};
	};
	long model_variant_override;
	union
	{
		long scenario_index;
		short scenario_placement_index;
	};
	union
	{
		byte bsp_policy;
		char signed_bsp_policy;
	};
	byte unknown15[0x3];
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	real scale;
	long player_index;
	long object_index;
	long team;
	s_effect_owner owner;
	union
	{
		dword change_color_mask;
		long tint_mask;
	};
	color3f tint_colors[4];
	union
	{
		long emblem_settings;
		dword emblem_bits;
	};
	dword permutation_mask;
	short broken_constraint_mask;
	short loosened_constraint_mask;
	union
	{
		short creature_ai_type;
		word controller_type;
	};
	word controller_size;
	byte has_location;
	byte unknownb9[0x3];
	s_location location;
};
CHECK_SIZE(s_object_placement_data, 0xc4);
CHECK_OFFSET(s_object_placement_data, tag_index, 0x0);
CHECK_OFFSET(s_object_placement_data, identifier, 0x4);
CHECK_OFFSET(s_object_placement_data, model_variant_override, 0xc);
CHECK_OFFSET(s_object_placement_data, scenario_index, 0x10);
CHECK_OFFSET(s_object_placement_data, scenario_placement_index, 0x10);
CHECK_OFFSET(s_object_placement_data, bsp_policy, 0x14);
CHECK_OFFSET(s_object_placement_data, signed_bsp_policy, 0x14);
CHECK_OFFSET(s_object_placement_data, flags, 0x18);
CHECK_OFFSET(s_object_placement_data, position, 0x1c);
CHECK_OFFSET(s_object_placement_data, forward, 0x28);
CHECK_OFFSET(s_object_placement_data, up, 0x34);
CHECK_OFFSET(s_object_placement_data, linear_velocity, 0x40);
CHECK_OFFSET(s_object_placement_data, angular_velocity, 0x4c);
CHECK_OFFSET(s_object_placement_data, scale, 0x58);
CHECK_OFFSET(s_object_placement_data, player_index, 0x5c);
CHECK_OFFSET(s_object_placement_data, object_index, 0x60);
CHECK_OFFSET(s_object_placement_data, team, 0x64);
CHECK_OFFSET(s_object_placement_data, owner, 0x68);
CHECK_OFFSET(s_object_placement_data, change_color_mask, 0x74);
CHECK_OFFSET(s_object_placement_data, tint_mask, 0x74);
CHECK_OFFSET(s_object_placement_data, tint_colors, 0x78);
CHECK_OFFSET(s_object_placement_data, emblem_settings, 0xa8);
CHECK_OFFSET(s_object_placement_data, emblem_bits, 0xa8);
CHECK_OFFSET(s_object_placement_data, permutation_mask, 0xac);
CHECK_OFFSET(s_object_placement_data, broken_constraint_mask, 0xb0);
CHECK_OFFSET(s_object_placement_data, loosened_constraint_mask, 0xb2);
CHECK_OFFSET(s_object_placement_data, creature_ai_type, 0xb4);
CHECK_OFFSET(s_object_placement_data, controller_type, 0xb4);
CHECK_OFFSET(s_object_placement_data, controller_size, 0xb6);
CHECK_OFFSET(s_object_placement_data, has_location, 0xb8);
CHECK_OFFSET(s_object_placement_data, location, 0xbc);

CHECK_OFFSET(s_object_placement_data, unique_id, 0x4);
CHECK_OFFSET(s_object_placement_data, origin_bsp_type_source, 0x8);
CHECK_OFFSET(s_object_placement_data, source, 0xb);

#endif
