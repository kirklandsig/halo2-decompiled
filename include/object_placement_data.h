/* The caller describes an object to place in the world. Its type can adjust the request or cancel it
   before the game allocates the object. */

#ifndef OBJECT_PLACEMENT_DATA_H
#define OBJECT_PLACEMENT_DATA_H

#include "base_definitions.h"
#include "effect_owner.h"
#include "object_queries.h"
#include "object_drawing_state.h"
#include "placement_identifier.h"
#include "layout_checks.h"

enum
{
	k_placement_prevent_inactive_deletion = 2,
	k_placement_allow_no_cluster = 4,  /* A grenade placed in a hand can start outside the map's clusters. */
	k_placement_skip_adjustment = 0x10,
	_placement_was_carried_bit = 5,
	k_placement_origin_and_type_bytes =
		offsetof(s_placement_identifier, source) - offsetof(s_placement_identifier, origin_bsp)
};

/* Callers fill in the placement after object_placement_set_defaults and pass it to object_new_from_placement.
   Damage uses s_damage_object_creation to copy the cluster and BSP together when a piece breaks off. */
struct s_object_placement_data
{
	long tag_index;  /* object definition, NONE cancels placement */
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
					byte origin_bsp_and_type[k_placement_origin_and_type_bytes];
					byte source;  /* 0xff requests a new identifier */
				};
			};
		};
	};
	long model_variant_override;  /* string ID, zero for the definition's default */
	union /* one field, read as two types to match the original's code */
	{
		long scenario_placement_index;  /* NONE without a scenario placement */
		short scenario_placement_index_low;
	};
	union
	{
		byte bsp_policy;  /* 0 allows transitions, 1 requires the origin BSP, 2 uses the scenario BSP mask */
		char signed_bsp_policy;
	};
	byte unknown15[0x3];
	/* Bit 0 mirrors the object. Bit 1 prevents deletion for inactivity during placement.
	   Bit 2 grants the same exception only while the object has no cluster. Bit 3 starts it at rest.
	   Bit 4 skips type adjustment. Bit 5 records that its creator was riding a platform. */
	dword flags;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;  /* world units per second */
	vector3f angular_velocity;  /* radians per second */
	real scale;

	long player_index;  /* player controlling the creating unit, or NONE */
	long object_index;  /* object that created this one, or NONE */
	long team;  /* creating unit's team, or NONE */
	s_effect_owner owner;  /* credited for damage */

	dword tint_mask;  /* one bit per supplied tint */
	color3f tint_colors[k_object_tint_limit];
	long emblem_settings;
	dword permutation_mask;  /* set bits leave the corresponding model regions at NONE */

	/* One bit per joint, recording constraints already broken or loosened when physics starts. */
	short broken_constraint_mask;
	short loosened_constraint_mask;
	union /* one field, read as two types to match the original's code */
	{
		short signed_controller_type;  /* NONE without a controller */
		word controller_type;
	};
	word controller_size;  /* extra bytes for the controller */
	byte has_location;  /* if clear and a map section (structure BSP) is loaded, object_find_location fills in location */
	byte unknownb9[0x3];
	s_location location;
};
CHECK_SIZE(s_object_placement_data, 0xc4);
CHECK_OFFSET(s_object_placement_data, tag_index, 0x0);
CHECK_OFFSET(s_object_placement_data, identifier, 0x4);
CHECK_OFFSET(s_object_placement_data, unique_id, 0x4);
CHECK_OFFSET(s_object_placement_data, origin_bsp_type_source, 0x8);
CHECK_OFFSET(s_object_placement_data, source, 0xb);
CHECK_OFFSET(s_object_placement_data, model_variant_override, 0xc);
CHECK_OFFSET(s_object_placement_data, scenario_placement_index, 0x10);
CHECK_OFFSET(s_object_placement_data, scenario_placement_index_low, 0x10);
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
CHECK_OFFSET(s_object_placement_data, tint_mask, 0x74);
CHECK_OFFSET(s_object_placement_data, tint_colors, 0x78);
CHECK_OFFSET(s_object_placement_data, emblem_settings, 0xa8);
CHECK_OFFSET(s_object_placement_data, permutation_mask, 0xac);
CHECK_OFFSET(s_object_placement_data, broken_constraint_mask, 0xb0);
CHECK_OFFSET(s_object_placement_data, loosened_constraint_mask, 0xb2);
CHECK_OFFSET(s_object_placement_data, signed_controller_type, 0xb4);
CHECK_OFFSET(s_object_placement_data, controller_type, 0xb4);
CHECK_OFFSET(s_object_placement_data, controller_size, 0xb6);
CHECK_OFFSET(s_object_placement_data, has_location, 0xb8);
CHECK_OFFSET(s_object_placement_data, location, 0xbc);

#endif
