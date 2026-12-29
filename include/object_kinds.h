/* Object kinds select the callbacks for an object. Searches combine their bits to select groups of kinds. */

#ifndef OBJECT_KINDS_H
#define OBJECT_KINDS_H

/* The object types, in the order of g_object_type_definition_table. A type's bit in a mask is 1 << type. */
enum e_object_kind
{
	_object_kind_biped = 0,
	_object_kind_vehicle,
	_object_kind_weapon,
	_object_kind_equipment,
	_object_kind_garbage,
	_object_kind_projectile,
	_object_kind_scenery,
	_object_kind_machine,
	_object_kind_control,
	_object_kind_light_fixture,
	_object_kind_sound_scenery,
	_object_kind_crate,
	_object_kind_creature,
	k_object_type_count
};

/* object_try_get and object_iterator_new select objects by these bits. */
enum e_object_type_flags
{
	k_object_biped_flag = 1 << _object_kind_biped,
	k_object_vehicle_flag = 1 << _object_kind_vehicle,
	k_object_weapon_flag = 1 << _object_kind_weapon,
	k_object_equipment_flag = 1 << _object_kind_equipment,
	k_object_garbage_flag = 1 << _object_kind_garbage,
	k_object_projectile_flag = 1 << _object_kind_projectile,
	k_object_scenery_flag = 1 << _object_kind_scenery,
	k_object_machine_flag = 1 << _object_kind_machine,
	k_object_control_flag = 1 << _object_kind_control,
	k_object_light_fixture_flag = 1 << _object_kind_light_fixture,
	k_object_sound_scenery_flag = 1 << _object_kind_sound_scenery,
	k_object_crate_flag = 1 << _object_kind_crate,
	k_object_creature_flag = 1 << _object_kind_creature,

	k_object_unit_mask = k_object_biped_flag | k_object_vehicle_flag,
	k_object_item_mask = k_object_weapon_flag | k_object_equipment_flag | k_object_garbage_flag,
	k_object_device_mask = k_object_machine_flag | k_object_control_flag | k_object_light_fixture_flag,
	k_object_all_types_mask = (1 << k_object_type_count) - 1,
	k_object_units_machines_crates_creatures_mask =
		k_object_unit_mask | k_object_machine_flag | k_object_crate_flag | k_object_creature_flag,
	k_object_units_scenery_machines_crates_mask =
		k_object_unit_mask | k_object_scenery_flag | k_object_machine_flag | k_object_crate_flag,
	/* When a change of level section displaces an unnamed object of one of these kinds,
	   the game hides it for later restoration. */
	k_object_persistent_placement_mask =
		k_object_unit_mask | k_object_item_mask | k_object_machine_flag |
		k_object_control_flag | k_object_crate_flag | k_object_creature_flag,
	k_object_units_items_crates_creatures_mask =
		k_object_unit_mask | k_object_item_mask | k_object_crate_flag | k_object_creature_flag,
	k_object_units_items_crates_mask = k_object_unit_mask | k_object_item_mask | k_object_crate_flag,
	k_object_units_weapons_scenery_crates_mask =
		k_object_unit_mask | k_object_weapon_flag | k_object_scenery_flag | k_object_crate_flag,
	k_object_items_machines_crates_mask = k_object_item_mask | k_object_machine_flag | k_object_crate_flag
};

/* A zero filter makes object_iterator_new visit every type. */
enum { k_object_iterator_all_types = 0 };

/* Interaction excludes garbage, projectiles, sound scenery and creatures. */
#define k_object_interaction_mask 0xffffebcf

/* Partial round cleanup skips scenery, devices and sound scenery. */
#define k_object_round_cleanup_mask 0xfffff83f
#define k_object_all_bits_mask 0xffffffff

#endif
