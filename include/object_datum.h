#ifndef OBJECT_DATUM_H
#define OBJECT_DATUM_H

#include "base_definitions.h"
#include "object_queries.h"
#include "layout_checks.h"

// Bits of object_flags. See object_lifecycle.h for the activation flags.
enum
{
	_object_hidden_bit = 0,
	_object_underwater_bit = 3,
	_object_has_attached_light_bit = 4,
	k_object_has_attached_light = 1 << _object_has_attached_light_bit,
	_object_has_looping_sound_bit = 5,
	k_object_has_looping_sound = 1 << _object_has_looping_sound_bit,
	_object_is_collidable_bit = 9,  /* it is among the collidable objects of its clusters */
	_object_is_mirrored_bit = 10,
	_object_never_fades_bit = 19,
	_object_collision_exclusion_bit = 20,
	_object_all_clusters_bit = 21,
	_object_uses_scripted_lighting_bit = 24,
	_object_keeps_node_orientations_bit = 29,  /* they are not animated */
	k_object_keeps_node_orientations = 1 << _object_keeps_node_orientations_bit,
	_object_has_deferred_nodes_bit = 30,  /* some were left out when it was last animated */
};

// motion_state_flags is the high byte of rigid_body_flags.
enum
{
	_object_motion_at_rest_bit = 0,
	k_motion_at_rest = 1 << _object_motion_at_rest_bit
};

/* the data that every object starts with */
struct s_object_common_datum
{
	long definition_index;
	union
	{
		dword object_flags;
		struct
		{
			dword is_hidden : 1;
			dword : 3;
			dword has_light_attachments : 1;
			dword : 1;
			dword has_node_lights : 1;
			dword : 25;
		};
	};
	byte unknown08[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	union { signed char attached_node_index; char parent_node; };
	byte ai_combat_flags;
	short scenario_placement_index;
	long next_garbage_index;
	long garbage_time;
	long emblem_settings;
	union
	{
		s_location location;
		struct
		{
			union { long leaf_index; dword leaf_bits; };
			union { long cluster_and_bsp; dword cluster_and_bsp_bits; };
		};
	};
	point3f bounds_center;
	real bounds_radius;
	point3f world_bounding_sphere_center;
	real world_bounding_sphere_radius;
	point3f dynamic_light_sphere_center;
	real dynamic_light_sphere_radius;
	long cluster_partition_index;
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	real scale;
	long identifier;
	union
	{
		long identifier_info;
		struct
		{
			short origin_bsp_index;
			union { signed char type; byte object_type; char type_code; };
			byte placement_source;
		};
	};
	short name_index;
	byte bsp_index;
	union { char map_item_index; byte map_item_code; };
	byte bsp_policy;
	char variant_index;
	byte ai_flags;
	byte awake_ticks;
	long havok_component_index;
	long platform_index;
	long last_active_time;
	union
	{
		word rigid_body_flags;
		struct { byte rigid_body_flags_low; byte motion_state_flags; };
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
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	long lighting_cache_index;
	short baked_lighting_index;
	byte unknownd2[2];
	long replication_entity_index;
	byte smoothing_flags;
	byte unknownd9[3];
	long widget_head;
	short broken_constraint_mask;
	short loosened_constraint_mask;
	real maximum_body_vitality;
	real maximum_shield_vitality;
	union { real body_vitality; long body_vitality_bits; };
	union { real shield_vitality; long shield_vitality_bits; };
	real recent_shield_damage;
	real recent_body_damage;
	union { real lingering_shield_damage; long lingering_shield_damage_bits; };
	union { real lingering_body_damage; long lingering_body_damage_bits; };
	short shield_stun_ticks;
	short body_stun_ticks;
	byte shield_damage_ticks;
	byte body_damage_ticks;
	union
	{
		byte vitality_flags;
		word vitality_flags_word;
		short signed_vitality_flags;
		struct { word : 2; word body_depleted : 1; word : 13; };
	};
	short root_node_size;
	short root_node_offset;
	short orientations_size;
	short orientations_offset;
	short node_matrices_size;
	short node_matrices_offset;
	short region_permutations_size;
	short region_permutations_offset;
	short attachments_size;
	short attachments_offset;
	short region_flags_size;
	short region_flags_offset;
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
CHECK_OFFSET(s_object_common_datum, parent_node, 0x18);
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
CHECK_OFFSET(s_object_common_datum, identifier, 0xa4);
CHECK_OFFSET(s_object_common_datum, identifier_info, 0xa8);
CHECK_OFFSET(s_object_common_datum, origin_bsp_index, 0xa8);
CHECK_OFFSET(s_object_common_datum, object_type, 0xaa);
CHECK_OFFSET(s_object_common_datum, type_code, 0xaa);
CHECK_OFFSET(s_object_common_datum, type, 0xaa);
CHECK_OFFSET(s_object_common_datum, name_index, 0xac);
CHECK_OFFSET(s_object_common_datum, bsp_index, 0xae);
CHECK_OFFSET(s_object_common_datum, map_item_code, 0xaf);
CHECK_OFFSET(s_object_common_datum, map_item_index, 0xaf);
CHECK_OFFSET(s_object_common_datum, bsp_policy, 0xb0);
CHECK_OFFSET(s_object_common_datum, variant_index, 0xb1);
CHECK_OFFSET(s_object_common_datum, awake_ticks, 0xb3);
CHECK_OFFSET(s_object_common_datum, havok_component_index, 0xb4);
CHECK_OFFSET(s_object_common_datum, platform_index, 0xb8);
CHECK_OFFSET(s_object_common_datum, last_active_time, 0xbc);
CHECK_OFFSET(s_object_common_datum, signed_rigid_body_flags, 0xc0);
CHECK_OFFSET(s_object_common_datum, rigid_body_flags, 0xc0);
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
CHECK_OFFSET(s_object_common_datum, lingering_shield_damage_bits, 0xfc);
CHECK_OFFSET(s_object_common_datum, lingering_body_damage_bits, 0x100);
CHECK_OFFSET(s_object_common_datum, lingering_body_damage, 0x100);
CHECK_OFFSET(s_object_common_datum, body_stun_ticks, 0x106);
CHECK_OFFSET(s_object_common_datum, shield_damage_ticks, 0x108);
CHECK_OFFSET(s_object_common_datum, body_damage_ticks, 0x109);
CHECK_OFFSET(s_object_common_datum, vitality_flags, 0x10a);
CHECK_OFFSET(s_object_common_datum, signed_vitality_flags, 0x10a);
CHECK_OFFSET(s_object_common_datum, vitality_flags_word, 0x10a);
CHECK_OFFSET(s_object_common_datum, root_node_offset, 0x10e);
CHECK_OFFSET(s_object_common_datum, orientations_size, 0x110);
CHECK_OFFSET(s_object_common_datum, orientations_offset, 0x112);
CHECK_OFFSET(s_object_common_datum, node_matrices_size, 0x114);
CHECK_OFFSET(s_object_common_datum, node_matrices_offset, 0x116);
CHECK_OFFSET(s_object_common_datum, region_permutations_size, 0x118);
CHECK_OFFSET(s_object_common_datum, region_permutations_offset, 0x11a);
CHECK_OFFSET(s_object_common_datum, attachments_size, 0x11c);
CHECK_OFFSET(s_object_common_datum, attachments_offset, 0x11e);
CHECK_OFFSET(s_object_common_datum, region_flags_size, 0x120);
CHECK_OFFSET(s_object_common_datum, region_flags_offset, 0x122);
CHECK_OFFSET(s_object_common_datum, change_colors_size, 0x124);
CHECK_OFFSET(s_object_common_datum, change_colors_offset, 0x126);
CHECK_OFFSET(s_object_common_datum, animation_state_offset, 0x12a);

/* an element of the object header data (g_object_headers); its flags have names in object_lifecycle.h */
struct s_object_header_datum
{
	short identifier;
	/* Flags mark active (0x01), awake (0x02), post-physics update (0x04), deferred update (0x08),
	   pending deletion (0x10), attached this tick (0x20), in clusters (0x40) and has a parent (0x80). */
	union
	{
		byte flags;
		struct { byte : 7; byte has_parent : 1; };
		struct { byte : 1; byte is_awake : 1; byte : 6; };
	};
	byte type;
	short cluster_index;
	byte unknown06[2];
	s_object_common_datum *object;
};
CHECK_OFFSET(s_object_header_datum, identifier, 0x0);
CHECK_OFFSET(s_object_header_datum, flags, 0x2);
CHECK_OFFSET(s_object_header_datum, cluster_index, 0x4);
CHECK_SIZE(s_object_header_datum, 0xc);

// The low half of the index selects the header that points to the object.
#define OBJECT_DATUM_AT(object_index) (((s_object_header_datum *)g_object_headers->data)[(object_index) & 0xffff].object)
CHECK_OFFSET(s_object_header_datum, type, 0x3);
CHECK_OFFSET(s_object_header_datum, object, 0x8);

CHECK_OFFSET(s_object_common_datum, motion_state_flags, 0xc1);
#endif
