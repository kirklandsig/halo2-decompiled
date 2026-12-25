#ifndef OBJECT_DATUM_H
#define OBJECT_DATUM_H

#include "base_definitions.h"
#include "object_queries.h"
#include <stddef.h>

/* the data that every object starts with */
struct s_object_common_datum
{
	long definition_index;
	dword object_flags;
	byte unknown08[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	union { signed char attached_node_index; char parent_node; };
	byte ai_combat_flags;
	short scenario_placement_index;
	byte unknown1c[4];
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
			word : 3;
			word physics_active : 1;
			word : 9;
		};
		struct
		{
			byte : 3;
			byte in_object_list : 1;
			byte : 4;
		};
	};
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	long lighting_cache_index;
	short lighting_cluster_index;
	byte unknownd2[2];
	long replication_entity_index;
	byte smoothing_flags;
	byte unknownd9[7];
	short unknowne0;
	short unknowne2;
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
	byte unknown108;
	byte unknown109;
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
typedef char assert_object_common_datum_size[(sizeof(s_object_common_datum) == 0x12c) ? 1 : -1];
typedef char assert_object_common_datum_definition_index[(offsetof(s_object_common_datum, definition_index) == 0x0) ? 1 : -1];
typedef char assert_object_common_datum_object_flags[(offsetof(s_object_common_datum, object_flags) == 0x4) ? 1 : -1];
typedef char assert_object_common_datum_next_sibling_index[(offsetof(s_object_common_datum, next_sibling_index) == 0xc) ? 1 : -1];
typedef char assert_object_common_datum_first_child_index[(offsetof(s_object_common_datum, first_child_index) == 0x10) ? 1 : -1];
typedef char assert_object_common_datum_parent_index[(offsetof(s_object_common_datum, parent_index) == 0x14) ? 1 : -1];
typedef char assert_object_common_datum_parent_node[(offsetof(s_object_common_datum, parent_node) == 0x18) ? 1 : -1];
typedef char assert_object_common_datum_attached_node_index[(offsetof(s_object_common_datum, attached_node_index) == 0x18) ? 1 : -1];
typedef char assert_object_common_datum_scenario_placement_index[(offsetof(s_object_common_datum, scenario_placement_index) == 0x1a) ? 1 : -1];
typedef char assert_object_common_datum_garbage_time[(offsetof(s_object_common_datum, garbage_time) == 0x20) ? 1 : -1];
typedef char assert_object_common_datum_emblem_settings[(offsetof(s_object_common_datum, emblem_settings) == 0x24) ? 1 : -1];
typedef char assert_object_common_datum_leaf_bits[(offsetof(s_object_common_datum, leaf_bits) == 0x28) ? 1 : -1];
typedef char assert_object_common_datum_leaf_index[(offsetof(s_object_common_datum, leaf_index) == 0x28) ? 1 : -1];
typedef char assert_object_common_datum_location[(offsetof(s_object_common_datum, location) == 0x28) ? 1 : -1];
typedef char assert_object_common_datum_cluster_and_bsp_bits[(offsetof(s_object_common_datum, cluster_and_bsp_bits) == 0x2c) ? 1 : -1];
typedef char assert_object_common_datum_cluster_and_bsp[(offsetof(s_object_common_datum, cluster_and_bsp) == 0x2c) ? 1 : -1];
typedef char assert_object_common_datum_location_cluster_index[(offsetof(s_object_common_datum, location.cluster_index) == 0x2c) ? 1 : -1];
typedef char assert_object_common_datum_location_bsp_index[(offsetof(s_object_common_datum, location.bsp_index) == 0x2e) ? 1 : -1];
typedef char assert_object_common_datum_bounds_center[(offsetof(s_object_common_datum, bounds_center) == 0x30) ? 1 : -1];
typedef char assert_object_common_datum_bounds_center_x[(offsetof(s_object_common_datum, bounds_center.x) == 0x30) ? 1 : -1];
typedef char assert_object_common_datum_bounds_center_y[(offsetof(s_object_common_datum, bounds_center.y) == 0x34) ? 1 : -1];
typedef char assert_object_common_datum_bounds_center_z[(offsetof(s_object_common_datum, bounds_center.z) == 0x38) ? 1 : -1];
typedef char assert_object_common_datum_bounds_radius[(offsetof(s_object_common_datum, bounds_radius) == 0x3c) ? 1 : -1];
typedef char assert_object_common_datum_world_bounding_sphere_radius[(offsetof(s_object_common_datum, world_bounding_sphere_radius) == 0x4c) ? 1 : -1];
typedef char assert_object_common_datum_cluster_partition_index[(offsetof(s_object_common_datum, cluster_partition_index) == 0x60) ? 1 : -1];
typedef char assert_object_common_datum_position[(offsetof(s_object_common_datum, position) == 0x64) ? 1 : -1];
typedef char assert_object_common_datum_position_x[(offsetof(s_object_common_datum, position.x) == 0x64) ? 1 : -1];
typedef char assert_object_common_datum_position_y[(offsetof(s_object_common_datum, position.y) == 0x68) ? 1 : -1];
typedef char assert_object_common_datum_position_z[(offsetof(s_object_common_datum, position.z) == 0x6c) ? 1 : -1];
typedef char assert_object_common_datum_forward_i[(offsetof(s_object_common_datum, forward.i) == 0x70) ? 1 : -1];
typedef char assert_object_common_datum_forward[(offsetof(s_object_common_datum, forward) == 0x70) ? 1 : -1];
typedef char assert_object_common_datum_forward_j[(offsetof(s_object_common_datum, forward.j) == 0x74) ? 1 : -1];
typedef char assert_object_common_datum_forward_k[(offsetof(s_object_common_datum, forward.k) == 0x78) ? 1 : -1];
typedef char assert_object_common_datum_up_i[(offsetof(s_object_common_datum, up.i) == 0x7c) ? 1 : -1];
typedef char assert_object_common_datum_up[(offsetof(s_object_common_datum, up) == 0x7c) ? 1 : -1];
typedef char assert_object_common_datum_up_j[(offsetof(s_object_common_datum, up.j) == 0x80) ? 1 : -1];
typedef char assert_object_common_datum_up_k[(offsetof(s_object_common_datum, up.k) == 0x84) ? 1 : -1];
typedef char assert_object_common_datum_linear_velocity_i[(offsetof(s_object_common_datum, linear_velocity.i) == 0x88) ? 1 : -1];
typedef char assert_object_common_datum_linear_velocity[(offsetof(s_object_common_datum, linear_velocity) == 0x88) ? 1 : -1];
typedef char assert_object_common_datum_linear_velocity_j[(offsetof(s_object_common_datum, linear_velocity.j) == 0x8c) ? 1 : -1];
typedef char assert_object_common_datum_linear_velocity_k[(offsetof(s_object_common_datum, linear_velocity.k) == 0x90) ? 1 : -1];
typedef char assert_object_common_datum_angular_velocity_i[(offsetof(s_object_common_datum, angular_velocity.i) == 0x94) ? 1 : -1];
typedef char assert_object_common_datum_angular_velocity[(offsetof(s_object_common_datum, angular_velocity) == 0x94) ? 1 : -1];
typedef char assert_object_common_datum_angular_velocity_j[(offsetof(s_object_common_datum, angular_velocity.j) == 0x98) ? 1 : -1];
typedef char assert_object_common_datum_angular_velocity_k[(offsetof(s_object_common_datum, angular_velocity.k) == 0x9c) ? 1 : -1];
typedef char assert_object_common_datum_scale[(offsetof(s_object_common_datum, scale) == 0xa0) ? 1 : -1];
typedef char assert_object_common_datum_identifier[(offsetof(s_object_common_datum, identifier) == 0xa4) ? 1 : -1];
typedef char assert_object_common_datum_identifier_info[(offsetof(s_object_common_datum, identifier_info) == 0xa8) ? 1 : -1];
typedef char assert_object_common_datum_origin_bsp_index[(offsetof(s_object_common_datum, origin_bsp_index) == 0xa8) ? 1 : -1];
typedef char assert_object_common_datum_object_type[(offsetof(s_object_common_datum, object_type) == 0xaa) ? 1 : -1];
typedef char assert_object_common_datum_type_code[(offsetof(s_object_common_datum, type_code) == 0xaa) ? 1 : -1];
typedef char assert_object_common_datum_type[(offsetof(s_object_common_datum, type) == 0xaa) ? 1 : -1];
typedef char assert_object_common_datum_name_index[(offsetof(s_object_common_datum, name_index) == 0xac) ? 1 : -1];
typedef char assert_object_common_datum_bsp_index[(offsetof(s_object_common_datum, bsp_index) == 0xae) ? 1 : -1];
typedef char assert_object_common_datum_map_item_code[(offsetof(s_object_common_datum, map_item_code) == 0xaf) ? 1 : -1];
typedef char assert_object_common_datum_map_item_index[(offsetof(s_object_common_datum, map_item_index) == 0xaf) ? 1 : -1];
typedef char assert_object_common_datum_bsp_policy[(offsetof(s_object_common_datum, bsp_policy) == 0xb0) ? 1 : -1];
typedef char assert_object_common_datum_variant_index[(offsetof(s_object_common_datum, variant_index) == 0xb1) ? 1 : -1];
typedef char assert_object_common_datum_awake_ticks[(offsetof(s_object_common_datum, awake_ticks) == 0xb3) ? 1 : -1];
typedef char assert_object_common_datum_havok_component_index[(offsetof(s_object_common_datum, havok_component_index) == 0xb4) ? 1 : -1];
typedef char assert_object_common_datum_platform_index[(offsetof(s_object_common_datum, platform_index) == 0xb8) ? 1 : -1];
typedef char assert_object_common_datum_last_active_time[(offsetof(s_object_common_datum, last_active_time) == 0xbc) ? 1 : -1];
typedef char assert_object_common_datum_signed_rigid_body_flags[(offsetof(s_object_common_datum, signed_rigid_body_flags) == 0xc0) ? 1 : -1];
typedef char assert_object_common_datum_rigid_body_flags[(offsetof(s_object_common_datum, rigid_body_flags) == 0xc0) ? 1 : -1];
typedef char assert_object_common_datum_owner_team[(offsetof(s_object_common_datum, owner_team) == 0xc2) ? 1 : -1];
typedef char assert_object_common_datum_credited_player_index[(offsetof(s_object_common_datum, credited_player_index) == 0xc4) ? 1 : -1];
typedef char assert_object_common_datum_owner_object_index[(offsetof(s_object_common_datum, owner_object_index) == 0xc8) ? 1 : -1];
typedef char assert_object_common_datum_lighting_cache_index[(offsetof(s_object_common_datum, lighting_cache_index) == 0xcc) ? 1 : -1];
typedef char assert_object_common_datum_lighting_cluster_index[(offsetof(s_object_common_datum, lighting_cluster_index) == 0xd0) ? 1 : -1];
typedef char assert_object_common_datum_replication_entity_index[(offsetof(s_object_common_datum, replication_entity_index) == 0xd4) ? 1 : -1];
typedef char assert_object_common_datum_smoothing_flags[(offsetof(s_object_common_datum, smoothing_flags) == 0xd8) ? 1 : -1];
typedef char assert_object_common_datum_unknowne0[(offsetof(s_object_common_datum, unknowne0) == 0xe0) ? 1 : -1];
typedef char assert_object_common_datum_unknowne2[(offsetof(s_object_common_datum, unknowne2) == 0xe2) ? 1 : -1];
typedef char assert_object_common_datum_body_vitality_bits[(offsetof(s_object_common_datum, body_vitality_bits) == 0xec) ? 1 : -1];
typedef char assert_object_common_datum_body_vitality[(offsetof(s_object_common_datum, body_vitality) == 0xec) ? 1 : -1];
typedef char assert_object_common_datum_shield_vitality_bits[(offsetof(s_object_common_datum, shield_vitality_bits) == 0xf0) ? 1 : -1];
typedef char assert_object_common_datum_shield_vitality[(offsetof(s_object_common_datum, shield_vitality) == 0xf0) ? 1 : -1];
typedef char assert_object_common_datum_recent_shield_damage[(offsetof(s_object_common_datum, recent_shield_damage) == 0xf4) ? 1 : -1];
typedef char assert_object_common_datum_recent_body_damage[(offsetof(s_object_common_datum, recent_body_damage) == 0xf8) ? 1 : -1];
typedef char assert_object_common_datum_lingering_shield_damage_bits[(offsetof(s_object_common_datum, lingering_shield_damage_bits) == 0xfc) ? 1 : -1];
typedef char assert_object_common_datum_lingering_body_damage_bits[(offsetof(s_object_common_datum, lingering_body_damage_bits) == 0x100) ? 1 : -1];
typedef char assert_object_common_datum_lingering_body_damage[(offsetof(s_object_common_datum, lingering_body_damage) == 0x100) ? 1 : -1];
typedef char assert_object_common_datum_body_stun_ticks[(offsetof(s_object_common_datum, body_stun_ticks) == 0x106) ? 1 : -1];
typedef char assert_object_common_datum_unknown108[(offsetof(s_object_common_datum, unknown108) == 0x108) ? 1 : -1];
typedef char assert_object_common_datum_unknown109[(offsetof(s_object_common_datum, unknown109) == 0x109) ? 1 : -1];
typedef char assert_object_common_datum_vitality_flags[(offsetof(s_object_common_datum, vitality_flags) == 0x10a) ? 1 : -1];
typedef char assert_object_common_datum_signed_vitality_flags[(offsetof(s_object_common_datum, signed_vitality_flags) == 0x10a) ? 1 : -1];
typedef char assert_object_common_datum_vitality_flags_word[(offsetof(s_object_common_datum, vitality_flags_word) == 0x10a) ? 1 : -1];
typedef char assert_object_common_datum_root_node_offset[(offsetof(s_object_common_datum, root_node_offset) == 0x10e) ? 1 : -1];
typedef char assert_object_common_datum_orientations_size[(offsetof(s_object_common_datum, orientations_size) == 0x110) ? 1 : -1];
typedef char assert_object_common_datum_orientations_offset[(offsetof(s_object_common_datum, orientations_offset) == 0x112) ? 1 : -1];
typedef char assert_object_common_datum_node_matrices_size[(offsetof(s_object_common_datum, node_matrices_size) == 0x114) ? 1 : -1];
typedef char assert_object_common_datum_node_matrices_offset[(offsetof(s_object_common_datum, node_matrices_offset) == 0x116) ? 1 : -1];
typedef char assert_object_common_datum_region_permutations_size[(offsetof(s_object_common_datum, region_permutations_size) == 0x118) ? 1 : -1];
typedef char assert_object_common_datum_region_permutations_offset[(offsetof(s_object_common_datum, region_permutations_offset) == 0x11a) ? 1 : -1];
typedef char assert_object_common_datum_attachments_size[(offsetof(s_object_common_datum, attachments_size) == 0x11c) ? 1 : -1];
typedef char assert_object_common_datum_attachments_offset[(offsetof(s_object_common_datum, attachments_offset) == 0x11e) ? 1 : -1];
typedef char assert_object_common_datum_region_flags_size[(offsetof(s_object_common_datum, region_flags_size) == 0x120) ? 1 : -1];
typedef char assert_object_common_datum_region_flags_offset[(offsetof(s_object_common_datum, region_flags_offset) == 0x122) ? 1 : -1];
typedef char assert_object_common_datum_change_colors_size[(offsetof(s_object_common_datum, change_colors_size) == 0x124) ? 1 : -1];
typedef char assert_object_common_datum_change_colors_offset[(offsetof(s_object_common_datum, change_colors_offset) == 0x126) ? 1 : -1];
typedef char assert_object_common_datum_animation_state_offset[(offsetof(s_object_common_datum, animation_state_offset) == 0x12a) ? 1 : -1];

/* an element of the object header data (g_object_headers) */
struct s_object_header_datum
{
	short identifier;
	byte flags;                           /* 1: active; 2: awake; 0x10: to be deleted at the end of the tick */
	byte type;
	short cluster_index;
	byte unknown06[2];
	s_object_common_datum *object;
};
typedef char assert_object_header_datum_identifier[(offsetof(s_object_header_datum, identifier) == 0x0) ? 1 : -1];
typedef char assert_object_header_datum_flags[(offsetof(s_object_header_datum, flags) == 0x2) ? 1 : -1];
typedef char assert_object_header_datum_cluster_index[(offsetof(s_object_header_datum, cluster_index) == 0x4) ? 1 : -1];
typedef char assert_object_header_datum_size[(sizeof(s_object_header_datum) == 0xc) ? 1 : -1];

// The low half of the index selects the header that points to the object.
#define OBJECT_DATUM_AT(object_index) (((s_object_header_datum *)g_object_headers->data)[(object_index) & 0xffff].object)
typedef char assert_object_header_datum_type[(offsetof(s_object_header_datum, type) == 0x3) ? 1 : -1];
typedef char assert_object_header_datum_object[(offsetof(s_object_header_datum, object) == 0x8) ? 1 : -1];

typedef char assert_object_common_datum_motion_state_flags[(offsetof(s_object_common_datum, motion_state_flags) == 0xc1) ? 1 : -1];
#endif
