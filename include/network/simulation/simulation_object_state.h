/* The saved state of an object in a network game, and the numbers of the fields that an update can
   carry. The state belongs to the object's entity, the simulation's record of an object that other
   machines must know (s_simulation_entity in simulation_entity_table.h).
   A network update selects the parts of an object that changed. Items, devices and weapons extend
   the common motion, vitality and damage fields. Units add theirs in simulation_objects.h.
   Start with s_simulation_object_state. */

#ifndef SIMULATION_OBJECT_STATE_H
#define SIMULATION_OBJECT_STATE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"
#include "object_drawing_state.h"

/* The number of each field in an update, and its bit in the update masks.
   The first ten fields belong to every object. Of these, only the first six can accompany creation.
   The numbers from 10 on depend on the type, so items and devices use the same number for different
   fields. A weapon keeps the item's rest field and adds its own fields from 11 on. */
enum
{
	k_object_dead_field = 0,
	k_object_dead_flag = 1 << k_object_dead_field,
	k_object_position_field = 1,
	k_object_position_flag = 1 << k_object_position_field,
	k_object_orientation_field = 2,
	k_object_orientation_flag = 1 << k_object_orientation_field,
	k_object_scale_field = 3,
	k_object_scale_flag = 1 << k_object_scale_field,
	k_object_linear_velocity_field = 4,
	k_object_linear_velocity_flag = 1 << k_object_linear_velocity_field,
	k_object_angular_velocity_field = 5,
	k_object_angular_velocity_flag = 1 << k_object_angular_velocity_field,
	k_object_body_vitality_field = 6,
	k_object_body_vitality_flag = 1 << k_object_body_vitality_field,
	k_object_shield_vitality_field = 7,
	k_object_shield_vitality_flag = 1 << k_object_shield_vitality_field,
	k_object_regions_field = 8,
	k_object_regions_flag = 1 << k_object_regions_field,
	k_object_constraints_field = 9,
	k_object_constraints_flag = 1 << k_object_constraints_field,
	k_object_update_field_count = 10,
	k_object_creation_update_mask = 0x3f,
	k_object_update_mask = 0x3ff,

	k_item_rest_field = 10,
	k_item_rest_flag = 0x400,
	k_item_extra_field_count = 1,
	k_item_update_mask = 0x7ff,

	k_device_position_field = 10,
	k_device_group_field = 11,
	k_device_position_flag = 0x400,
	k_device_group_flag = 0x800,
	k_device_extra_field_count = 2,
	k_device_position_fields_mask = 0xc00,

	k_weapon_multiplayer_state_field = 11,
	k_weapon_objective_slot_field = 12,
	k_weapon_ammo_field = 13,
	k_weapon_multiplayer_state_flag = 0x800,
	k_weapon_objective_slot_flag = 0x1000,
	k_weapon_ammo_flag = 0x2000,
	k_weapon_extra_field_count = 3,
	k_weapon_extra_fields_mask = 0x3800
};

/* The sizes in bits of a weapon's round counts and battery use, and the number of objective slots.
   A carried weapon and a weapon on the ground use the same ammunition and battery encoding.
   A seven-bit fraction is sent as a number from 0 to 126, where 126 stands for 1.
   k_battery_fraction_step is 1/126. compare_states treats smaller differences in battery use as equal.
   When an ammunition update is requested, change collection reports any difference in battery use.
   In flag and bomb games, slots 0 to 7 belong to the teams and slot 8 is neutral. */
enum
{
	k_seven_bit_fraction_bits = 7,
	k_seven_bit_fraction_maximum = 126,
	k_objective_slot_count = 9,
	k_loaded_round_bits = 8,
	k_reserve_round_bits = 11
};
#define k_seven_bit_fraction_scale 126.0f
#define k_battery_fraction_step 0.007936508f

enum { k_object_smoothing_words = 10 };

/* The state common to every object. The entity keeps these fields between updates.
   In an update, each field numbered above has a presence bit, which tells the reader whether the
   field follows. A vitality update includes its recharge switch. A constraint update sends the
   joint count and, if it is nonzero, both constraint masks. */
struct s_simulation_object_state
{
	point3f position;
	vector3f forward;
	vector3f up;
	real scale; /* 0 to 10 */
	vector3f linear_velocity; /* world units per second */
	vector3f angular_velocity; /* radians per second */
	union
	{
		real body_vitality; /* -1 to 1 */
		long body_vitality_bits;
	};
	bool can_recharge_body;
	byte unknown45[0x3];
	real shield_vitality; /* 0 to 3 */
	bool can_recharge_shield;
	union
	{
		bool dead;
		byte dead_byte;
	};
	byte unknown4e[0x2];
	byte region_count; /* regions in use, though an update sends the whole array */
	byte region_states[k_model_region_limit]; /* damage stage for each model region */
	byte joint_count; /* one bit per joint in each mask */
	word broken_constraint_mask;
	word loosened_constraint_mask;
	byte unknown66[0x2];
};
CHECK_SIZE(s_simulation_object_state, 0x68);
CHECK_OFFSET(s_simulation_object_state, position, 0x0);
CHECK_OFFSET(s_simulation_object_state, forward, 0xc);
CHECK_OFFSET(s_simulation_object_state, up, 0x18);
CHECK_OFFSET(s_simulation_object_state, scale, 0x24);
CHECK_OFFSET(s_simulation_object_state, linear_velocity, 0x28);
CHECK_OFFSET(s_simulation_object_state, angular_velocity, 0x34);
CHECK_OFFSET(s_simulation_object_state, body_vitality, 0x40);
CHECK_OFFSET(s_simulation_object_state, can_recharge_body, 0x44);
CHECK_OFFSET(s_simulation_object_state, shield_vitality, 0x48);
CHECK_OFFSET(s_simulation_object_state, can_recharge_shield, 0x4c);
CHECK_OFFSET(s_simulation_object_state, dead, 0x4d);
CHECK_OFFSET(s_simulation_object_state, dead_byte, 0x4d);
CHECK_OFFSET(s_simulation_object_state, body_vitality_bits, 0x40);
CHECK_OFFSET(s_simulation_object_state, region_count, 0x50);
CHECK_OFFSET(s_simulation_object_state, region_states, 0x51);
CHECK_OFFSET(s_simulation_object_state, joint_count, 0x61);
CHECK_OFFSET(s_simulation_object_state, broken_constraint_mask, 0x62);
CHECK_OFFSET(s_simulation_object_state, loosened_constraint_mask, 0x64);

/* The common state as the entity holds it in memory. The item and device states below extend it.
   The entity keeps a local s_object_smoothing_state (simulation_objects.cpp) after the transmitted
   fields. It holds the displayed pose while a network correction blends out. */
struct s_simulation_object_entity_state : s_simulation_object_state
{
	long smoothing[k_object_smoothing_words];
};
CHECK_SIZE(s_simulation_object_entity_state, 0x90);
CHECK_OFFSET(s_simulation_object_entity_state, smoothing, 0x68);

/* Items and projectiles share this state, including whether their physics is at rest. */
struct s_simulation_item_state : s_simulation_object_entity_state
{
	union
	{
		bool at_rest;
		byte at_rest_byte;
	};
	byte unknown91[0x3];
};
CHECK_SIZE(s_simulation_item_state, 0x94);
CHECK_OFFSET(s_simulation_item_state, at_rest, 0x90);
CHECK_OFFSET(s_simulation_item_state, at_rest_byte, 0x90);

/* The device entity adds two positions to the common state. position_value tells how far the device
   has moved through its range. group_position is the target that its group asks it to reach.
   A device may still be moving toward its group's target. Both positions range from 0 to 1.
   They are separate from the object's position in the world. */
struct s_simulation_device_state : s_simulation_object_entity_state
{
	real position_value;
	real group_position;
};
CHECK_SIZE(s_simulation_device_state, 0x98);
CHECK_OFFSET(s_simulation_device_state, position_value, 0x90);
CHECK_OFFSET(s_simulation_device_state, group_position, 0x94);

/* The weapon entity adds objective state, ammunition and battery use to the item state. */
struct s_simulation_weapon_state : s_simulation_item_state
{
	/* Bits 0 to 3 hold status bits 8 to 11 of an objective weapon. They travel in k_weapon_multiplayer_state_field. */
	byte multiplayer_flags;
	byte unknown95[0x1];
	union
	{
		short objective_slot; /* NONE or 0 to 8 */
		word unsigned_objective_slot;
	};
	union
	{
		short loaded_round_count;
		word unsigned_loaded_round_count;
	};
	union
	{
		short reserve_round_count;
		word unsigned_reserve_round_count;
	};
	union
	{
		real battery_used_fraction;
		long battery_used_fraction_bits;
	};
};
CHECK_SIZE(s_simulation_weapon_state, 0xa0);
CHECK_OFFSET(s_simulation_weapon_state, multiplayer_flags, 0x94);
CHECK_OFFSET(s_simulation_weapon_state, objective_slot, 0x96);
CHECK_OFFSET(s_simulation_weapon_state, unsigned_objective_slot, 0x96);
CHECK_OFFSET(s_simulation_weapon_state, loaded_round_count, 0x98);
CHECK_OFFSET(s_simulation_weapon_state, unsigned_loaded_round_count, 0x98);
CHECK_OFFSET(s_simulation_weapon_state, reserve_round_count, 0x9a);
CHECK_OFFSET(s_simulation_weapon_state, unsigned_reserve_round_count, 0x9a);
CHECK_OFFSET(s_simulation_weapon_state, battery_used_fraction, 0x9c);
CHECK_OFFSET(s_simulation_weapon_state, battery_used_fraction_bits, 0x9c);

#endif
