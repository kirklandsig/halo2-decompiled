/* What a collision query can hit, which surfaces it skips and how the game identifies the hit. */

#ifndef COLLISION_FLAGS_H
#define COLLISION_FLAGS_H

/* The bits of a collision query's flags: what it tests, what it skips and when it stops.
   collision_queries.cpp tests the level, fog planes, instances and objects separately.
   Object kinds occupy bits 4 through 16 in e_object_kind order. When collision_trace_line requests
   objects but selects no kinds, as in k_collision_shot_mask, it tests all kinds.
   collision_point_is_inside_solid requires explicit kinds.
   If neither crossing direction is selected, collision_trace_line tests both entry into solid
   space and exit from it.
   collision_flags_to_test_flags moves bits 23 through 28 down to bits 0 through 5.
   The collision tree (BSP) tests the first five. Bit 25 skips a crossing when both leaves
   are marked for two-sided surfaces. This test uses the leaf flags.
   The searches over clusters and objects use the any-hit flag to stop early. */
enum e_collision_query_bits
{
	k_collision_level_bit = 0, /* report level hits, even though the line trace always walks the level BSP */
	k_collision_fog_planes_bit = 1,
	k_collision_instances_bit = 2,
	k_collision_with_objects_bit = 3,
	k_collision_biped_bit = 4,
	k_collision_vehicle_bit = 5,
	k_collision_weapon_bit = 6,
	k_collision_equipment_bit = 7,
	k_collision_garbage_bit = 8,
	k_collision_projectile_bit = 9,
	k_collision_scenery_bit = 10,
	k_collision_machine_bit = 11,
	k_collision_control_bit = 12,
	k_collision_light_fixture_bit = 13,
	k_collision_sound_scenery_bit = 14,
	k_collision_crate_bit = 15,
	k_collision_creature_bit = 16,
	k_collision_skip_children_bit = 17,
	k_collision_require_pathfinding_bit = 18,
	/* Skips objects that a level script has excluded with object_set_collision_exclusion. That sets their
	   _object_collision_exclusion_bit (object_datum.h). None of the masks below has this flag. */
	k_collision_skip_excluded_bit = 19,
	k_collision_skip_depleted_bipeds_bit = 20,
	k_collision_skip_crates_excluded_from_damage_bit = 21,
	/* Skips bipeds whose definition has bit 1 set. The biped copies that bit into bit 3 of biped_flags.
	   Of the masks below, only k_collision_teleporter_exit_mask has this flag. */
	k_collision_skip_bipeds_with_definition_bit_set_bit = 22,
	k_collision_entering_solid_bit = 23,
	k_collision_leaving_solid_bit = 24,
	k_collision_skip_two_sided_bit = 25,
	/* Skips surfaces with k_surface_shot_pass_through_flag. Shot and sight queries use it. */
	k_collision_skip_shot_pass_through_bit = 26,
	k_collision_skip_breakable_bit = 27,
	k_collision_any_hit_bit = 28,
	/* Rounding can put the hit point in the wrong leaf. The line trace tries to move it
	   into open space along the surface normal, then back along the line if needed. */
	k_collision_adjust_hit_point_bit = 29,
	k_collision_require_lightmap_bit = 30
};

/* The masks of those bits, one by one, and then the combinations that the game's queries use. */
enum e_collision_query_flags
{
	k_collision_level_flag = 1 << k_collision_level_bit,
	k_collision_fog_planes_flag = 1 << k_collision_fog_planes_bit,
	k_collision_instances_flag = 1 << k_collision_instances_bit,
	k_collision_with_objects_flag = 1 << k_collision_with_objects_bit,
	k_collision_biped_flag = 1 << k_collision_biped_bit,
	k_collision_vehicle_flag = 1 << k_collision_vehicle_bit,
	k_collision_weapon_flag = 1 << k_collision_weapon_bit,
	k_collision_equipment_flag = 1 << k_collision_equipment_bit,
	k_collision_garbage_flag = 1 << k_collision_garbage_bit,
	k_collision_projectile_flag = 1 << k_collision_projectile_bit,
	k_collision_scenery_flag = 1 << k_collision_scenery_bit,
	k_collision_machine_flag = 1 << k_collision_machine_bit,
	k_collision_control_flag = 1 << k_collision_control_bit,
	k_collision_light_fixture_flag = 1 << k_collision_light_fixture_bit,
	k_collision_sound_scenery_flag = 1 << k_collision_sound_scenery_bit,
	k_collision_crate_flag = 1 << k_collision_crate_bit,
	k_collision_creature_flag = 1 << k_collision_creature_bit,
	k_collision_skip_children_flag = 1 << k_collision_skip_children_bit,
	k_collision_require_pathfinding_flag = 1 << k_collision_require_pathfinding_bit,
	k_collision_skip_excluded_flag = 1 << k_collision_skip_excluded_bit,
	k_collision_skip_depleted_bipeds_flag = 1 << k_collision_skip_depleted_bipeds_bit,
	k_collision_skip_crates_excluded_from_damage_flag = 1 << k_collision_skip_crates_excluded_from_damage_bit,
	k_collision_skip_bipeds_with_definition_bit_set_flag = 1 << k_collision_skip_bipeds_with_definition_bit_set_bit,
	k_collision_entering_solid_flag = 1 << k_collision_entering_solid_bit,
	k_collision_leaving_solid_flag = 1 << k_collision_leaving_solid_bit,
	k_collision_skip_two_sided_flag = 1 << k_collision_skip_two_sided_bit,
	k_collision_skip_shot_pass_through_flag = 1 << k_collision_skip_shot_pass_through_bit,
	k_collision_skip_breakable_flag = 1 << k_collision_skip_breakable_bit,
	k_collision_any_hit_flag = 1 << k_collision_any_hit_bit,
	k_collision_adjust_hit_point_flag = 1 << k_collision_adjust_hit_point_bit,
	k_collision_require_lightmap_flag = 1 << k_collision_require_lightmap_bit,

	k_collision_instances_and_objects_mask = k_collision_instances_flag | k_collision_with_objects_flag,
	k_collision_fog_instances_and_objects_mask =
		k_collision_fog_planes_flag | k_collision_instances_and_objects_mask,
	k_collision_both_directions_mask = k_collision_entering_solid_flag | k_collision_leaving_solid_flag,
	k_collision_level_geometry_mask =
		k_collision_level_flag | k_collision_instances_flag | k_collision_entering_solid_flag,
	k_collision_geometry_and_objects_mask = k_collision_level_geometry_mask | k_collision_with_objects_flag,
	k_collision_pathfinding_mask = k_collision_geometry_and_objects_mask | k_collision_require_pathfinding_flag,
	k_collision_scenery_machines_crates_mask =
		k_collision_scenery_flag | k_collision_machine_flag | k_collision_crate_flag,
	k_collision_camera_obstruction_mask =
		k_collision_geometry_and_objects_mask | k_collision_scenery_machines_crates_mask,
	k_collision_camera_obstruction_with_fog_mask =
		k_collision_camera_obstruction_mask | k_collision_fog_planes_flag,
	k_collision_path_clearance_mask =
		k_collision_camera_obstruction_mask | k_collision_vehicle_flag | k_collision_leaving_solid_flag,
	k_collision_eye_position_mask =
		k_collision_camera_obstruction_mask | k_collision_vehicle_flag | k_collision_skip_shot_pass_through_flag,
	k_collision_sight_line_mask =
		k_collision_eye_position_mask | k_collision_skip_two_sided_flag | k_collision_any_hit_flag,
	k_collision_ai_sight_mask =
		k_collision_eye_position_mask | k_collision_fog_planes_flag | k_collision_leaving_solid_flag,
	k_collision_ai_sight_any_hit_mask = k_collision_ai_sight_mask | k_collision_any_hit_flag,
	k_collision_ai_sight_any_hit_without_vehicles_mask =
		k_collision_camera_obstruction_with_fog_mask | k_collision_skip_shot_pass_through_flag |
		k_collision_leaving_solid_flag | k_collision_any_hit_flag,
	k_collision_shot_mask =
		k_collision_geometry_and_objects_mask | k_collision_fog_planes_flag |
		k_collision_skip_shot_pass_through_flag | k_collision_adjust_hit_point_flag,
	k_collision_item_placement_mask =
		k_collision_camera_obstruction_mask | k_collision_control_flag |
		k_collision_skip_depleted_bipeds_flag | k_collision_skip_shot_pass_through_flag |
		k_collision_adjust_hit_point_flag,
	k_collision_light_sphere_mask =
		k_collision_level_flag | k_collision_entering_solid_flag |
		k_collision_leaving_solid_flag | k_collision_skip_shot_pass_through_flag | k_collision_skip_breakable_flag,
	k_collision_damage_mask = k_collision_eye_position_mask | k_collision_skip_crates_excluded_from_damage_flag,
	k_collision_level_geometry_skip_shot_pass_through_mask =
		k_collision_level_geometry_mask | k_collision_skip_shot_pass_through_flag,
	k_collision_geometry_any_hit_mask =
		k_collision_level_geometry_skip_shot_pass_through_mask | k_collision_any_hit_flag,
	/* lightmap_trace_triangle uses this mask to limit object hits to scenery and machines.
	   Only k_collision_lightmap_objects_mask requires objects to have lightmap models. */
	k_collision_lightmap_scenery_machines_mask =
		k_collision_geometry_and_objects_mask | k_collision_scenery_flag |
		k_collision_machine_flag | k_collision_skip_shot_pass_through_flag,
	k_collision_teleporter_exit_mask =
		k_collision_with_objects_flag | k_collision_biped_flag |
		k_collision_vehicle_flag | k_collision_skip_depleted_bipeds_flag |
		k_collision_skip_bipeds_with_definition_bit_set_flag,
	k_collision_suspension_mask =
		k_collision_scenery_machines_crates_mask | k_collision_instances_and_objects_mask |
		k_collision_level_flag | k_collision_vehicle_flag,
	k_collision_units_both_directions_mask =
		k_collision_with_objects_flag | k_collision_biped_flag | k_collision_vehicle_flag |
		k_collision_both_directions_mask,
	k_collision_lightmap_objects_mask =
		k_collision_geometry_and_objects_mask | k_collision_skip_shot_pass_through_flag |
		k_collision_require_lightmap_flag,
	k_collision_liquid_mask =
		k_collision_geometry_and_objects_mask | k_collision_skip_two_sided_flag |
		k_collision_skip_shot_pass_through_flag,
	k_collision_clear_position_mask =
		k_collision_geometry_any_hit_mask | k_collision_with_objects_flag | k_collision_scenery_flag,
	k_collision_ground_shadow_mask =
		k_collision_level_flag | k_collision_entering_solid_flag | k_collision_skip_shot_pass_through_flag,
	k_collision_projectile_objects_mask =
		k_collision_with_objects_flag | k_collision_entering_solid_flag | k_collision_skip_shot_pass_through_flag,
	k_collision_decal_mask =
		k_collision_level_geometry_mask | k_collision_fog_planes_flag | k_collision_adjust_hit_point_flag,
	k_collision_object_types_mask = (1 << k_collision_skip_children_bit) - k_collision_biped_flag
};

/* What a query hit: s_collision_test_result.type */
enum e_collision_hit
{
	_collision_hit_nothing = 0,
	_collision_hit_level = 1,
	_collision_hit_fog_plane = 2,
	_collision_hit_instance = 3,  /* of the level's geometry */
	_collision_hit_object = 4,
};

/* The flags of a surface of a collision mesh, as far as the code tells them apart */
enum
{
	_surface_breakable_bit = 3,
	_surface_moves_things_bit = 5,

	k_surface_two_sided_flag = 1,
	/* Shot and sight queries pass through these surfaces. Decals cannot attach to them. */
	k_surface_shot_pass_through_flag = 2,
	k_surface_breakable_flag = 1 << _surface_breakable_bit,
	k_surface_moves_things_flag = 1 << _surface_moves_things_bit,  /* what lies on it */
	k_surface_without_decals_mask = k_surface_two_sided_flag | k_surface_shot_pass_through_flag |
		k_surface_breakable_flag | k_surface_moves_things_flag,
};

/* Another flag of a surface. It is tested on the last surface of a collision tree only.
   c_bsp_surface_collection leaves that surface out of its count and key walk.
   collision_instance_passes_filter rejects a geometry instance whose last surface has this flag. */
#define k_collision_surface_excluded_flag 0x10

#endif
