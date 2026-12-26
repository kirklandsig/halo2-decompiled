/* The request that makes a unit act, and the calls that send one. The request types and their handlers are in
   unit_request_dispatch.cpp. */

#ifndef UNIT_REQUESTS_H
#define UNIT_REQUESTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* A request to a unit (0x20 bytes): its type, an index in g_unit_request_definition_table, and the
   arguments that this type takes. */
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
		// Vaulting, climbing onto an obstacle and landing use the same pose.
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
			bool immediate;
			bool silent;
		} weapon_switch;
		struct
		{
			bool cancel;
			bool immediate;
			byte unknown06[2];
			point3f origin;
			vector3f direction;
		} throw_grenade;
		/* type 0x1a; the variant (0 to 3) picks the strike */
		struct
		{
			short animation_variant;
			bool has_melee_facing;
			byte unknown07;
			vector3f facing;
		} melee_animation;
		/* For types 0x17 and 0x18, finish_immediately finishes matching animations on the unit and
		   its children at once. Otherwise should_hold_animation pauses the playing channels. */
		struct
		{
			bool finish_immediately;
			bool should_hold_animation;
		} playback_options;
		/* type 0x1d; true when the unit leaves in a hurry */
		struct
		{
			bool hurried;
		} dismount;
		/* For type 0x20, true requests death after animated ejection via the bit hs_unit_request_kill
		   sets. A nonzero byte at +5 ends the ejection immediately without saving this flag. */
		struct
		{
			bool request_death;
			bool eject_immediately;
		} vehicle_ejection;
		/* Type 0x35 turns the unit toward the horizontal part of vector if has_vector is set. */
		struct
		{
			bool has_vector;
			byte unknown5[3];
			vector3f vector;
		} weapon_deployment;
		/* For type 0x19, mode 1 blends for 0.1 seconds and 2 for 0.2. Other modes skip the blend.
		   An unparented unit turns toward the horizontal direction in target if has_impulse_facing is set. */
		struct
		{
			union
			{
				byte mode;
				char blend;
			};
			byte unknown5[3];
			long animation;
			bool has_impulse_facing;
			byte unknownd[3];
			long target[2];
		} animation_impulse;
		/* For types 0x24 and 0x25, cover_mode 1 to 3 selects a pose. Mode 0 derives it from the
		   current animation, as do requests to take cover in pose 7 or peek in pose 6. */
		struct
		{
			point3f point;
			vector3f facing;
			short cover_mode;
		} cover_pose;
		/* type 0x2d; the variant (0 to 3) picks the pose */
		struct
		{
			short animation_variant;
			byte unknown6[2];
			point3f point;
			vector3f vector;
		} perch_pose;
		/* type 0x1c */
		struct
		{
			long object_index;
			short seat_index;
			bool skips_entry_animation;
			bool forces_seat_entry;
		} vehicle_entry;
		/* type 0x1b */
		struct
		{
			short mode;
			byte flags;
			byte unknown7;
			long target_index;
		} melee_attack;
		/* type 0x14 */
		struct
		{
			long weapon_index;
			short mode;
		} weapon_pickup;
		/* type 0x15 */
		struct
		{
			long player_index;
		} weapon_trade;
		/* type 0x21 */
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
		/* type 0x26 */
		struct
		{
			long mode;
			long state_name;
		} named_pose;
		/* type 0x29 */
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
		/* type 0x2e */
		struct
		{
			union
			{
				point3f target;
				vector3f target_vector;
			};
		} leap;
		/* type 0x31 */
		struct
		{
			short hold_ticks;
			short animation_variant;
		} revival;
		/* type 0x32 */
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
		byte arguments[0x20 - 0x4];
	};
};
CHECK_SIZE(s_unit_request, 0x20);
CHECK_OFFSET(s_unit_request, throw_grenade.origin, 8);
CHECK_OFFSET(s_unit_request, throw_grenade.direction, 0x14);
CHECK_OFFSET(s_unit_request, weapon_switch.immediate, 4);
CHECK_OFFSET(s_unit_request, weapon_switch.silent, 5);
CHECK_OFFSET(s_unit_request, animation_impulse.target, 0x10);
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
CHECK_OFFSET(s_unit_request, named_pose.state_name, 0x8);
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
CHECK_OFFSET(s_unit_request, perch_pose.vector, 0x14);

/* sends a request; returns whether the unit performs it */
bool unit_request_dispatch(long unit_index, s_unit_request *request);
/* a request with no arguments */
bool unit_request_by_type(long unit_index, long type);

#endif
