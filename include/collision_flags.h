#ifndef COLLISION_FLAGS_H
#define COLLISION_FLAGS_H

/* collision_queries.cpp tests the level, fog planes, instances and objects separately.
   Object kinds occupy bits 4 through 16. collision_flags_to_test_flags passes bits 23
   through 28 to the surface test. */
enum e_collision_query_bits
{
	k_collision_level_bit = 0,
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
	k_collision_skip_excluded_bit = 19,
	k_collision_skip_depleted_bipeds_bit = 20,
	k_collision_skip_marked_crates_bit = 21,
	k_collision_skip_marked_bipeds_bit = 22,
	k_collision_entering_solid_bit = 23,
	k_collision_leaving_solid_bit = 24,
	k_collision_skip_two_sided_bit = 25,
	k_collision_skip_surface_mask_2_bit = 26,
	k_collision_skip_breakable_bit = 27,
	k_collision_any_hit_bit = 28,
	k_collision_adjust_hit_point_bit = 29,
	k_collision_require_lightmap_bit = 30
};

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
	k_collision_skip_marked_crates_flag = 1 << k_collision_skip_marked_crates_bit,
	k_collision_skip_marked_bipeds_flag = 1 << k_collision_skip_marked_bipeds_bit,
	k_collision_entering_solid_flag = 1 << k_collision_entering_solid_bit,
	k_collision_leaving_solid_flag = 1 << k_collision_leaving_solid_bit,
	k_collision_skip_two_sided_flag = 1 << k_collision_skip_two_sided_bit,
	k_collision_skip_surface_mask_2_flag = 1 << k_collision_skip_surface_mask_2_bit,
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
	k_collision_camera_obstruction_with_fog_mask = k_collision_camera_obstruction_mask | k_collision_fog_planes_flag,
	k_collision_path_clearance_mask =
		k_collision_camera_obstruction_mask | k_collision_vehicle_flag | k_collision_leaving_solid_flag,
	k_collision_eye_position_mask =
		k_collision_camera_obstruction_mask | k_collision_vehicle_flag | k_collision_skip_surface_mask_2_flag,
	k_collision_sight_line_mask =
		k_collision_eye_position_mask | k_collision_skip_two_sided_flag | k_collision_any_hit_flag,
	k_collision_ai_sight_mask =
		k_collision_eye_position_mask | k_collision_fog_planes_flag | k_collision_leaving_solid_flag,
	k_collision_ai_sight_any_hit_mask = k_collision_ai_sight_mask | k_collision_any_hit_flag,
	k_collision_ai_sight_any_hit_without_vehicles_mask =
		k_collision_camera_obstruction_with_fog_mask | k_collision_skip_surface_mask_2_flag |
		k_collision_leaving_solid_flag | k_collision_any_hit_flag,
	k_collision_shot_mask =
		k_collision_geometry_and_objects_mask | k_collision_fog_planes_flag |
		k_collision_skip_surface_mask_2_flag | k_collision_adjust_hit_point_flag,
	k_collision_item_placement_mask =
		k_collision_camera_obstruction_mask | k_collision_control_flag |
		k_collision_skip_depleted_bipeds_flag | k_collision_skip_surface_mask_2_flag | k_collision_adjust_hit_point_flag,
	k_collision_light_sphere_mask =
		k_collision_level_flag | k_collision_entering_solid_flag |
		k_collision_leaving_solid_flag | k_collision_skip_surface_mask_2_flag | k_collision_skip_breakable_flag,
	k_collision_damage_mask = k_collision_eye_position_mask | k_collision_skip_marked_crates_flag,
	k_collision_level_geometry_skip_surface_mask_2_mask =
		k_collision_level_geometry_mask | k_collision_skip_surface_mask_2_flag,
	k_collision_geometry_any_hit_mask =
		k_collision_level_geometry_skip_surface_mask_2_mask | k_collision_any_hit_flag,
	k_collision_lightmap_scenery_machines_mask =
		k_collision_geometry_and_objects_mask | k_collision_scenery_flag |
		k_collision_machine_flag | k_collision_skip_surface_mask_2_flag,
	k_collision_teleporter_exit_mask =
		k_collision_with_objects_flag | k_collision_biped_flag |
		k_collision_vehicle_flag | k_collision_skip_depleted_bipeds_flag | k_collision_skip_marked_bipeds_flag,
	k_collision_suspension_mask =
		k_collision_scenery_machines_crates_mask | k_collision_instances_and_objects_mask |
		k_collision_level_flag | k_collision_vehicle_flag,
	k_collision_units_both_directions_mask =
		k_collision_with_objects_flag | k_collision_biped_flag | k_collision_vehicle_flag | k_collision_both_directions_mask,
	k_collision_lightmap_objects_mask =
		k_collision_geometry_and_objects_mask | k_collision_skip_surface_mask_2_flag | k_collision_require_lightmap_flag,
	k_collision_liquid_mask =
		k_collision_geometry_and_objects_mask | k_collision_skip_two_sided_flag | k_collision_skip_surface_mask_2_flag,
	k_collision_clear_position_mask =
		k_collision_geometry_any_hit_mask | k_collision_with_objects_flag | k_collision_scenery_flag,
	k_collision_ground_shadow_mask =
		k_collision_level_flag | k_collision_entering_solid_flag | k_collision_skip_surface_mask_2_flag,
	k_collision_projectile_objects_mask =
		k_collision_with_objects_flag | k_collision_entering_solid_flag | k_collision_skip_surface_mask_2_flag,
	k_collision_decal_mask =
		k_collision_level_geometry_mask | k_collision_fog_planes_flag | k_collision_adjust_hit_point_flag,
	k_collision_object_types_mask = (1 << k_collision_skip_children_bit) - k_collision_biped_flag
};

#endif
