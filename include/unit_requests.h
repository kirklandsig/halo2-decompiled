/* A unit request names an action and supplies any arguments it needs. Start with
   e_unit_request_type in unit_request_dispatch.h. Some actions need only the type.
   For example, the reload type selects both the hand and the magazine.
   For actions that take arguments, find the corresponding member of s_unit_request below.
   At the end of this file, unit_request_dispatch sends a filled request and unit_request_by_type
   sends one with zeroed arguments. The type selects a handler from g_unit_request_definition_table. */

#ifndef UNIT_REQUESTS_H
#define UNIT_REQUESTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_unit_request_argument_bytes = 0x1c,
	k_unit_impulse_facing_components = 2
};

/* The caller sets type and fills only the union member the action needs, if any.
   The handler copies any state needed on later ticks into the unit's action block. */
struct s_unit_request
{
	long type;
	union
	{
		struct
		{
			bool leave_hand_empty;
		} drop_weapon;
		struct
		{
			byte unknown04[4];
			vector3f facing;
			point3f point;
		} exit_vertical;
		/* Vaulting, climbing onto an obstacle and landing share a position and facing. */
		struct
		{
			point3f point;
			vector3f facing;
		} positioned_pose;
		struct
		{
			bool immediate;
		} takeoff;
		struct
		{
			bool has_facing;
			byte unknown05[3];
			point2f facing;
		} prepare_jump;
		struct
		{
			bool immediate; /* Put the old weapon away without waiting for its animation. */
			bool silent; /* Also skip the draw delay if the new weapon is drawn in this call. */
		} weapon_switch;
		struct
		{
			bool cancel; /* Show the animated throw without spending a grenade. The network sends release separately. */
			bool immediate; /* Skip the animation and supply origin and direction for release. Ignore cancel. */
			byte unknown06[2];
			point3f origin;
			vector3f direction;
		} throw_grenade;
		/* On the ground, variants 0 to 3 select the melee animation. */
		struct
		{
			short animation_variant;
			bool has_melee_facing;
			byte unknown07;
			vector3f facing;
		} melee_animation;
		/* When opening or closing, finish_immediately equal to 1 finishes matching animations
		   on the unit and its immediate children at once. Otherwise, should_hold_animation
		   equal to 1 pauses the unit's playing transition, base and slow movement channels. */
		struct
		{
			byte finish_immediately;
			byte should_hold_animation;
		} playback_options;
		/* A hurried exit puts a biped in the idle pose instead of the airborne pose.
		   Both exits add the motion of the exit animation to the rider's velocity. */
		struct
		{
			bool hurried;
		} dismount;
		/* Animated ejection saves request_death. Immediate ejection uses the previously saved value. */
		struct
		{
			bool request_death;
			bool eject_immediately;
		} vehicle_ejection;
		/* The unit plants its weapon. With has_facing it first turns toward the horizontal part of facing. */
		struct
		{
			bool has_facing;
			byte unknown5[3];
			vector3f facing;
		} weapon_deployment;
		/* An impulse plays a single animation. Mode 1 blends into it for 0.1 seconds and 2 for 0.2. Other modes
		   skip the blend. An unparented unit turns toward the direction in facing_bits if has_impulse_facing is
		   set. */
		struct
		{
			char mode;
			byte unknown5[3];
			long animation;
			bool has_impulse_facing;
			byte unknownd[3];
			long facing_bits[k_unit_impulse_facing_components]; /* The two horizontal components, as the bits of reals. */
		} animation_impulse;
		/* For cover and peeking, cover_mode 1 to 3 selects a pose. Mode 0 derives it from the
		   current animation, as do requests to take cover while peeking or peek while in cover. */
		struct
		{
			point3f point;
			vector3f facing;
			short cover_mode;
		} cover_pose;
		/* The unit perches at a point. Variants 0 to 3 pick the pose. */
		struct
		{
			short animation_variant;
			byte unknown6[2];
			point3f point;
			vector3f facing;
		} perch_pose;
		/* The seat index belongs to object_index. This can be a child unit that the vehicle's
		   model variant attaches to it. */
		struct
		{
			long object_index;
			short seat_index;
			bool skips_entry_animation;
			bool forces_seat_entry;
		} vehicle_entry;
		/* A melee attack. Mode 0 follows up, 1 strikes and 2 lunges. */
		struct
		{
			short mode;
			byte suppress_hit_damage; /* Nonzero for a replicated strike, which deals no damage to its target. */
			byte unknown7;
			long target_index;
		} melee_attack;
		/* Use the _give_weapon modes in unit_object_type.h. Both best modes require an empty primary
		   hand. Pickup rejects _give_weapon_strip_inventory and _give_weapon_offhand_immediate. */
		struct
		{
			long weapon_index;
			short mode;
		} weapon_pickup;
		/* The player offering a weapon to this unit. */
		struct
		{
			long player_index;
		} weapon_trade;
		/* The unit flipping the vehicle supplies the damage owner. */
		struct
		{
			long flipper_index;
		} vehicle_flip;
		/* A climb. When immediate it skips the entry animation, as a takeoff does. */
		struct
		{
			point3f point;
			point2f facing;
			byte immediate;
		} vertical;
		/* mode is the pose code stored in the unit's action block. animation_mode_name selects
		   the mode in which the unit tries _animation_enter, then _animation_idle. */
		struct
		{
			long mode;
			long animation_mode_name;
		} named_pose;
		/* Smash the target ahead (0), to the left (1) or to the right (2). */
		struct
		{
			union
			{
				short mode;
				byte mode_byte;
			};
			byte unknown06[2];
			long target_index;
		} obstacle;
		/* Destination for a leap out of a pose. */
		struct
		{
			union
			{
				point3f target;
				vector3f target_vector;
			};
		} leap;
		/* Hold at revival marker 0 or 1. A nonpositive duration selects two seconds. */
		struct
		{
			short hold_ticks;
			short animation_variant;
		} revival;
		/* The vehicle releases a member of this squad at the requested placement. */
		struct
		{
			union
			{
				short squad_index;
				word squad_index_bits;
			};
			union
			{
				word placement_index;
				short signed_placement_index;
			};
		} squad_spawn;
		byte arguments[k_unit_request_argument_bytes];
	};
};
CHECK_SIZE(s_unit_request, 0x20);
CHECK_OFFSET(s_unit_request, throw_grenade.origin, 8);
CHECK_OFFSET(s_unit_request, throw_grenade.direction, 0x14);
CHECK_OFFSET(s_unit_request, weapon_switch.immediate, 4);
CHECK_OFFSET(s_unit_request, weapon_switch.silent, 5);
CHECK_OFFSET(s_unit_request, animation_impulse.facing_bits, 0x10);
CHECK_OFFSET(s_unit_request, vehicle_entry.skips_entry_animation, 0xa);
CHECK_OFFSET(s_unit_request, vehicle_entry.forces_seat_entry, 0xb);
CHECK_OFFSET(s_unit_request, drop_weapon.leave_hand_empty, 4);
CHECK_OFFSET(s_unit_request, exit_vertical.facing, 8);
CHECK_OFFSET(s_unit_request, exit_vertical.point, 0x14);
CHECK_OFFSET(s_unit_request, positioned_pose.point, 4);
CHECK_OFFSET(s_unit_request, positioned_pose.facing, 0x10);
CHECK_OFFSET(s_unit_request, prepare_jump.facing, 8);
CHECK_OFFSET(s_unit_request, melee_animation.facing, 8);
CHECK_OFFSET(s_unit_request, weapon_pickup.weapon_index, 0x4);
CHECK_OFFSET(s_unit_request, weapon_pickup.mode, 0x8);
CHECK_OFFSET(s_unit_request, weapon_trade.player_index, 0x4);
CHECK_OFFSET(s_unit_request, vehicle_flip.flipper_index, 0x4);
CHECK_OFFSET(s_unit_request, vertical.point, 0x4);
CHECK_OFFSET(s_unit_request, vertical.facing, 0x10);
CHECK_OFFSET(s_unit_request, vertical.immediate, 0x18);
CHECK_OFFSET(s_unit_request, takeoff.immediate, 0x4);
CHECK_OFFSET(s_unit_request, named_pose.mode, 0x4);
CHECK_OFFSET(s_unit_request, named_pose.animation_mode_name, 0x8);
CHECK_OFFSET(s_unit_request, obstacle.mode, 0x4);
CHECK_OFFSET(s_unit_request, obstacle.mode_byte, 0x4);
CHECK_OFFSET(s_unit_request, obstacle.target_index, 0x8);
CHECK_OFFSET(s_unit_request, leap.target, 0x4);
CHECK_OFFSET(s_unit_request, leap.target_vector, 0x4);
CHECK_OFFSET(s_unit_request, revival.hold_ticks, 0x4);
CHECK_OFFSET(s_unit_request, revival.animation_variant, 0x6);
CHECK_OFFSET(s_unit_request, squad_spawn.squad_index, 0x4);
CHECK_OFFSET(s_unit_request, squad_spawn.squad_index_bits, 0x4);
CHECK_OFFSET(s_unit_request, squad_spawn.placement_index, 0x6);
CHECK_OFFSET(s_unit_request, squad_spawn.signed_placement_index, 0x6);
CHECK_OFFSET(s_unit_request, perch_pose.animation_variant, 0x4);
CHECK_OFFSET(s_unit_request, perch_pose.point, 0x8);
CHECK_OFFSET(s_unit_request, perch_pose.facing, 0x14);

/* Run the request handler and return true if it accepts the request.
   Wake the unit and its parents first. Pass the handler's result unchanged to the caller
   and report it to the local player who controls the unit after the request.
   An immediate grenade throw returns false even when it releases the grenade. */
bool unit_request_dispatch(long unit_index, s_unit_request *request);

/* Send a request with all argument bytes zero and return true if its handler accepts it.
   Pass the handler's result through unchanged. */
bool unit_request_by_type(long unit_index, long type);

#endif
