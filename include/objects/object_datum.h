/* Describes how an object index leads to the object's data. Start at OBJECT_DATUM_AT near the end.
   The index selects an s_object_header_datum in g_object_headers. The header points to the object's
   current address. The s_object_common_datum comes first, followed by the data for its type and any
   extra blocks. */

#ifndef OBJECT_DATUM_H
#define OBJECT_DATUM_H

#include "base_definitions.h"
#include "object_queries.h"
#include "placement_identifier.h"
#include "layout_checks.h"

/* The low half of an object index is its slot in g_object_headers. */
#define k_object_pool_index_mask 0xffff

/* Some of the bits of object_flags. object_lifecycle.h names bits 1, 8 and 17 (always active, in clusters, delete on
   deactivation). object_memory_and_update.h names bit 16 (no shadow). Other files name the bits they use, such as
   bit 26 (child created by the model variant) in unit_object_type.h. */
enum
{
	_object_hidden_bit = 0,
	k_object_hidden_flag = 1 << _object_hidden_bit,
	_object_underwater_bit = 3,
	_object_has_attached_light_bit = 4,
	k_object_has_attached_light = 1 << _object_has_attached_light_bit,
	_object_has_looping_sound_bit = 5,
	k_object_has_looping_sound = 1 << _object_has_looping_sound_bit,
	_object_has_effect_lights_bit = 6,  /* effects have put lights on its nodes */
	k_object_has_effect_lights_flag = 1 << _object_has_effect_lights_bit,
	_object_removed_from_world_bit = 7,  /* kept out of the level, as while a unit stows it. _object_hidden_bit is separate */
	k_object_removed_from_world_flag = 1 << _object_removed_from_world_bit,
	_object_is_collidable_bit = 9,  /* selects the colliding partition when the object enters clusters */
	_object_is_mirrored_bit = 10,
	_object_outside_structure_bit = 18,  /* the location used to place the object has no cluster */
	_object_never_fades_bit = 19,
	_object_collision_exclusion_bit = 20,
	_object_all_clusters_bit = 21,
	/* For the path search. The first marks scenery and machines with sectors (patches of navigable surface) of their
	   own, of which only the marked parts are obstacles. The second alone leaves the whole object out of the
	   obstacles. */
	k_object_has_pathfinding_bit = 22,
	k_object_has_pathfinding_flag = 1 << k_object_has_pathfinding_bit,
	k_object_skip_pathfinding_obstacle_bit = 23,
	k_object_skip_pathfinding_obstacle_flag = 1 << k_object_skip_pathfinding_obstacle_bit,
	_object_uses_scripted_lighting_bit = 24,
	_object_keeps_node_orientations_bit = 29,  /* they are not animated */
	k_object_keeps_node_orientations = 1 << _object_keeps_node_orientations_bit,
	_object_has_deferred_nodes_bit = 30,  /* some were left out when it was last animated */
};

/* motion_state_flags is the high byte of rigid_body_flags. */
enum
{
	_object_motion_at_rest_bit = 0,
	k_motion_at_rest = 1 << _object_motion_at_rest_bit
};

/* The part of an object's data that is the same for every kind of object. The object memory pool holds it.
   s_item_object in items.cpp groups the axes and velocities for rotation. The short views in
   object_attachments.h and object_placement_flags.h name individual physics and placement bits. */
struct s_object_common_datum
{
	long definition_index;  /* object tag */
	union
	{
		dword object_flags;
		struct
		{
			dword is_hidden : 1;
			dword : 3;
			dword has_attached_light : 1;
			dword : 1;
			dword has_effect_lights : 1;
			dword : 1;
			dword is_in_clusters : 1;
			dword : 23;
		};
	};
	byte unknown08[4];

	/* Each parent links its children through next_sibling_index. NONE ends the chain. */
	long next_sibling_index;
	long first_child_index;
	long parent_index;  /* NONE for a root object */
	signed char attached_node_index;  /* node on the parent */
	byte ai_combat_flags;
	short scenario_placement_index;  /* NONE when the object has no scenario placement */

	long next_garbage_index;  /* next object on the garbage list, from the newest to the oldest, NONE at the end */
	long garbage_time;  /* earliest game tick for cleanup */
	long emblem_settings;

	union
	{
		s_location location;
		struct
		{
			union
			{
				long leaf_index;
				dword leaf_bits;
			};
			union
			{
				long cluster_and_bsp;
				dword cluster_and_bsp_bits;
			};
		};
	};
	point3f bounds_center;
	real bounds_radius;
	point3f world_bounding_sphere_center;  /* sphere used for cluster membership */
	real world_bounding_sphere_radius;
	point3f dynamic_light_sphere_center;  /* defaults to the main bounds */
	real dynamic_light_sphere_radius;
	long cluster_partition_index;  /* head of the object's cluster links, or NONE */

	/* Position and axes are relative to the parent node while attached. */
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;  /* world units per second */
	vector3f angular_velocity;  /* radians per second */
	real scale;

	/* These two 32-bit fields form the s_placement_identifier.
	   The origin BSP is the section of the level the placement comes from. */
	union
	{
		s_placement_identifier placement_identifier;
		struct
		{
			long unique_id;
			union
			{
				long origin_bsp_type_source;  /* the fields below, copied together */
				struct
				{
					short origin_bsp_index;  /* NONE for a runtime placement */
					union /* one field, read as two types to match the original's code */
					{
						signed char signed_object_type;
						byte object_type;
					};
					byte placement_source;
				};
			};
		};
	};
	short name_index;  /* scenario object name, or NONE */
	byte bsp_index;  /* departure BSP for the next map transition, 0xff if unspecified */
	char map_item_index;  /* index of the multiplayer placement that spawned this item or vehicle, or NONE */
	/* Which level sections can keep this object when the BSP changes, an e_object_bsp_policy
	   (scenario_object_placement.cpp). These are the live object's values. In the scenario, 0 requests the
	   default and 1 allows transitions. */
	byte bsp_policy;  /* 0 allows transitions, 1 requires the origin BSP, 2 uses the scenario BSP mask */
	char variant_index;  /* index in the model, or NONE */
	byte ai_flags;
	byte awake_ticks;  /* ticks left that keep an animated object awake after creation */

	long physlib_component_index;  /* NONE without a physics component */
	long platform_index;  /* carrier object index, used with the current and previous platform contact flags */
	long last_active_time;  /* game tick used to measure inactivity */
	union
	{
		word rigid_body_flags;
		struct
		{
			byte rigid_body_flags_low;
			byte motion_state_flags;
		};
		short signed_rigid_body_flags;
		struct
		{
			word : 1;
			word was_carried_by_platform : 1;
			word carried_by_platform : 1;
			word in_carrier_list_word : 1;
			word : 2;
			word physics_active : 1;
			word : 9;
		};
		struct
		{
			byte : 3;
			byte in_carrier_list : 1;
			byte : 4;
		};
	};

	/* Damage credit from the placement owner. Missing indices and team start at NONE. */
	short owner_team;
	long credited_player_index;
	long owner_object_index;

	long lighting_cache_index;  /* NONE initially, check the slot owner before reuse */
	short baked_lighting_index;  /* match in the loaded structure, or NONE */
	byte unknownd2[2];
	long replication_entity_index;  /* NONE until assigned a simulation entity */
	byte smoothing_flags;
	byte unknownd9[3];
	long widget_head;  /* first attached widget (antenna, cloth or liquid), or NONE */
	short broken_constraint_mask;
	short loosened_constraint_mask;

	real maximum_body_vitality;
	real maximum_shield_vitality;
	union
	{
		real body_vitality;
		long body_vitality_bits;
	};
	union
	{
		real shield_vitality;
		long shield_vitality_bits;
	};
	/* A hit adds to both the recent and the lingering amount. Each fades after its own delay and at its own rate
	   (damage_decay_recent_amounts). A scripted shield fade overrides both rules for shield damage. */
	real recent_shield_damage;
	real recent_body_damage;
	real lingering_shield_damage;
	real lingering_body_damage;
	short shield_stun_ticks;  /* ticks until recharge, 0x7fff for permanent stun */
	short body_stun_ticks;  /* ticks until body recharge */
	/* Damage timers count up from a hit to at most 127, with 0xff for no timer. During a scripted
	   shield fade, shield_damage_ticks counts down and lingering_shield_damage is the change per tick. */
	byte shield_damage_ticks;
	byte body_damage_ticks;
	union
	{
		byte vitality_flags;
		word vitality_flags_word;
		short signed_vitality_flags;
		struct
		{
			word : 2;
			word body_depleted : 1;
			word : 13;
		};
	};

	/* Each pair gives a size in bytes and a byte offset from the start of this object.
	   A block of size zero has offset NONE. */
	short previous_orientations_size;  /* stored orientations for pose blending */
	short previous_orientations_offset;
	short orientations_size;
	short orientations_offset;
	short node_matrices_size;
	short node_matrices_offset;
	short region_permutations_size;  /* three arrays with one entry per model region, see object_regions.h */
	short region_permutations_offset;
	short attachments_size;
	short attachments_offset;
	short region_states_size;  /* one s_object_region_state per damage region, numbered apart from the model regions */
	short region_states_offset;
	short change_colors_size;
	short change_colors_offset;
	short animation_state_size;
	short animation_state_offset;
};
CHECK_SIZE(s_object_common_datum, 0x12c);
CHECK_OFFSET(s_object_common_datum, definition_index, 0x0);
CHECK_OFFSET(s_object_common_datum, object_flags, 0x4);
CHECK_OFFSET(s_object_common_datum, next_sibling_index, 0xc);
CHECK_OFFSET(s_object_common_datum, first_child_index, 0x10);
CHECK_OFFSET(s_object_common_datum, parent_index, 0x14);
CHECK_OFFSET(s_object_common_datum, attached_node_index, 0x18);
CHECK_OFFSET(s_object_common_datum, scenario_placement_index, 0x1a);
CHECK_OFFSET(s_object_common_datum, next_garbage_index, 0x1c);
CHECK_OFFSET(s_object_common_datum, garbage_time, 0x20);
CHECK_OFFSET(s_object_common_datum, emblem_settings, 0x24);
CHECK_OFFSET(s_object_common_datum, leaf_bits, 0x28);
CHECK_OFFSET(s_object_common_datum, leaf_index, 0x28);
CHECK_OFFSET(s_object_common_datum, location, 0x28);
CHECK_OFFSET(s_object_common_datum, cluster_and_bsp_bits, 0x2c);
CHECK_OFFSET(s_object_common_datum, cluster_and_bsp, 0x2c);
CHECK_OFFSET(s_object_common_datum, location.cluster_index, 0x2c);
CHECK_OFFSET(s_object_common_datum, location.bsp_index, 0x2e);
CHECK_OFFSET(s_object_common_datum, bounds_center, 0x30);
CHECK_OFFSET(s_object_common_datum, bounds_center.x, 0x30);
CHECK_OFFSET(s_object_common_datum, bounds_center.y, 0x34);
CHECK_OFFSET(s_object_common_datum, bounds_center.z, 0x38);
CHECK_OFFSET(s_object_common_datum, bounds_radius, 0x3c);
CHECK_OFFSET(s_object_common_datum, world_bounding_sphere_center, 0x40);
CHECK_OFFSET(s_object_common_datum, world_bounding_sphere_radius, 0x4c);
CHECK_OFFSET(s_object_common_datum, cluster_partition_index, 0x60);
CHECK_OFFSET(s_object_common_datum, position, 0x64);
CHECK_OFFSET(s_object_common_datum, position.x, 0x64);
CHECK_OFFSET(s_object_common_datum, position.y, 0x68);
CHECK_OFFSET(s_object_common_datum, position.z, 0x6c);
CHECK_OFFSET(s_object_common_datum, forward.i, 0x70);
CHECK_OFFSET(s_object_common_datum, forward, 0x70);
CHECK_OFFSET(s_object_common_datum, forward.j, 0x74);
CHECK_OFFSET(s_object_common_datum, forward.k, 0x78);
CHECK_OFFSET(s_object_common_datum, up.i, 0x7c);
CHECK_OFFSET(s_object_common_datum, up, 0x7c);
CHECK_OFFSET(s_object_common_datum, up.j, 0x80);
CHECK_OFFSET(s_object_common_datum, up.k, 0x84);
CHECK_OFFSET(s_object_common_datum, linear_velocity.i, 0x88);
CHECK_OFFSET(s_object_common_datum, linear_velocity, 0x88);
CHECK_OFFSET(s_object_common_datum, linear_velocity.j, 0x8c);
CHECK_OFFSET(s_object_common_datum, linear_velocity.k, 0x90);
CHECK_OFFSET(s_object_common_datum, angular_velocity.i, 0x94);
CHECK_OFFSET(s_object_common_datum, angular_velocity, 0x94);
CHECK_OFFSET(s_object_common_datum, angular_velocity.j, 0x98);
CHECK_OFFSET(s_object_common_datum, angular_velocity.k, 0x9c);
CHECK_OFFSET(s_object_common_datum, scale, 0xa0);
CHECK_OFFSET(s_object_common_datum, placement_identifier, 0xa4);
CHECK_OFFSET(s_object_common_datum, unique_id, 0xa4);
CHECK_OFFSET(s_object_common_datum, origin_bsp_type_source, 0xa8);
CHECK_OFFSET(s_object_common_datum, origin_bsp_index, 0xa8);
CHECK_OFFSET(s_object_common_datum, object_type, 0xaa);
CHECK_OFFSET(s_object_common_datum, signed_object_type, 0xaa);
CHECK_OFFSET(s_object_common_datum, name_index, 0xac);
CHECK_OFFSET(s_object_common_datum, bsp_index, 0xae);
CHECK_OFFSET(s_object_common_datum, map_item_index, 0xaf);
CHECK_OFFSET(s_object_common_datum, bsp_policy, 0xb0);
CHECK_OFFSET(s_object_common_datum, variant_index, 0xb1);
CHECK_OFFSET(s_object_common_datum, awake_ticks, 0xb3);
CHECK_OFFSET(s_object_common_datum, physlib_component_index, 0xb4);
CHECK_OFFSET(s_object_common_datum, platform_index, 0xb8);
CHECK_OFFSET(s_object_common_datum, last_active_time, 0xbc);
CHECK_OFFSET(s_object_common_datum, signed_rigid_body_flags, 0xc0);
CHECK_OFFSET(s_object_common_datum, rigid_body_flags, 0xc0);
CHECK_OFFSET(s_object_common_datum, motion_state_flags, 0xc1);
CHECK_OFFSET(s_object_common_datum, owner_team, 0xc2);
CHECK_OFFSET(s_object_common_datum, credited_player_index, 0xc4);
CHECK_OFFSET(s_object_common_datum, owner_object_index, 0xc8);
CHECK_OFFSET(s_object_common_datum, lighting_cache_index, 0xcc);
CHECK_OFFSET(s_object_common_datum, baked_lighting_index, 0xd0);
CHECK_OFFSET(s_object_common_datum, replication_entity_index, 0xd4);
CHECK_OFFSET(s_object_common_datum, smoothing_flags, 0xd8);
CHECK_OFFSET(s_object_common_datum, widget_head, 0xdc);
CHECK_OFFSET(s_object_common_datum, broken_constraint_mask, 0xe0);
CHECK_OFFSET(s_object_common_datum, loosened_constraint_mask, 0xe2);
CHECK_OFFSET(s_object_common_datum, body_vitality_bits, 0xec);
CHECK_OFFSET(s_object_common_datum, body_vitality, 0xec);
CHECK_OFFSET(s_object_common_datum, shield_vitality_bits, 0xf0);
CHECK_OFFSET(s_object_common_datum, shield_vitality, 0xf0);
CHECK_OFFSET(s_object_common_datum, recent_shield_damage, 0xf4);
CHECK_OFFSET(s_object_common_datum, recent_body_damage, 0xf8);
CHECK_OFFSET(s_object_common_datum, lingering_shield_damage, 0xfc);
CHECK_OFFSET(s_object_common_datum, lingering_body_damage, 0x100);
CHECK_OFFSET(s_object_common_datum, body_stun_ticks, 0x106);
CHECK_OFFSET(s_object_common_datum, shield_damage_ticks, 0x108);
CHECK_OFFSET(s_object_common_datum, body_damage_ticks, 0x109);
CHECK_OFFSET(s_object_common_datum, vitality_flags, 0x10a);
CHECK_OFFSET(s_object_common_datum, signed_vitality_flags, 0x10a);
CHECK_OFFSET(s_object_common_datum, vitality_flags_word, 0x10a);
CHECK_OFFSET(s_object_common_datum, previous_orientations_offset, 0x10e);
CHECK_OFFSET(s_object_common_datum, orientations_size, 0x110);
CHECK_OFFSET(s_object_common_datum, orientations_offset, 0x112);
CHECK_OFFSET(s_object_common_datum, node_matrices_size, 0x114);
CHECK_OFFSET(s_object_common_datum, node_matrices_offset, 0x116);
CHECK_OFFSET(s_object_common_datum, region_permutations_size, 0x118);
CHECK_OFFSET(s_object_common_datum, region_permutations_offset, 0x11a);
CHECK_OFFSET(s_object_common_datum, attachments_size, 0x11c);
CHECK_OFFSET(s_object_common_datum, attachments_offset, 0x11e);
CHECK_OFFSET(s_object_common_datum, region_states_size, 0x120);
CHECK_OFFSET(s_object_common_datum, region_states_offset, 0x122);
CHECK_OFFSET(s_object_common_datum, change_colors_size, 0x124);
CHECK_OFFSET(s_object_common_datum, change_colors_offset, 0x126);
CHECK_OFFSET(s_object_common_datum, animation_state_offset, 0x12a);

/* A slot in g_object_headers. The allocator uses s_object_allocation_header to update the
   pointer when the object moves.
   s_object_attachment_header reads just this pointer. */
struct s_object_header_datum
{
	short identifier;  /* high half of the object index, zero for a free slot */
	union
	{
		byte flags;  /* activation and update flags in object_lifecycle.h */
		struct
		{
			byte : 7;
			byte has_parent : 1;
		};
		struct
		{
			byte : 1;
			byte is_awake : 1;
			byte : 6;
		};
	};
	byte type;  /* e_object_kind */
	short cluster_index;  /* NONE until placed in a cluster */
	short size;  /* allocated bytes including extra blocks and alignment space */
	s_object_common_datum *object;
};
CHECK_SIZE(s_object_header_datum, 0xc);
CHECK_OFFSET(s_object_header_datum, identifier, 0x0);
CHECK_OFFSET(s_object_header_datum, flags, 0x2);
CHECK_OFFSET(s_object_header_datum, type, 0x3);
CHECK_OFFSET(s_object_header_datum, cluster_index, 0x4);
CHECK_OFFSET(s_object_header_datum, size, 0x6);
CHECK_OFFSET(s_object_header_datum, object, 0x8);

/* Returns a pointer to the object's common data. The low half of the index selects the header slot.
   The caller must supply a live index. */
#define OBJECT_DATUM_AT(object_index) \
	(((s_object_header_datum *)g_object_headers->data)[(object_index) & k_object_pool_index_mask].object)

#endif
