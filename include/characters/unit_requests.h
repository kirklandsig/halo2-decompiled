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

/* animation_impulse.mode: how long the animation blends in. Any other mode asks for no blend. */
enum
{
	_impulse_blend_short = 1, /* 0.1 seconds */
	_impulse_blend_long = 2 /* 0.2 seconds */
};

/* cover_pose.cover_mode: the side to which the unit looks out of its cover. _cover_from_pose changes between cover
   and peeking without leaving the spot. The animations number the sides in the same way, so _animation_cover_1 is
   to the right. */
enum
{
	_cover_from_pose = 0,
	_cover_pose_right = 1,
	_cover_pose_left = 2,
	_cover_pose_center = 3
};

/* melee_attack.mode. The end of an attack asks for the follow-up. */
enum
{
	_melee_follow_up = 0,
	_melee_strike = 1,
	_melee_lunge = 2
};

/* smash_obstacle.mode: the way the blow sends the obstacle, which stands ahead of the unit */
enum
{
	_smash_ahead = 0,
	_smash_left = 1,
	_smash_right = 2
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
			bool leave_hand_empty; /* Counts only for the primary hand. The offhand never selects a replacement on a drop. */
		} drop_weapon;
		/* Leave a climb. The exit animation is placed at the point and faces the given way. */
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
		/* Start flying. An immediate takeoff skips the animation. */
		struct
		{
			bool immediate;
		} takeoff;
		/* Play the animation that comes before a jump. With has_facing, an unattached unit turns toward facing. */
		struct
		{
			bool has_facing;
			byte unknown05[3];
			point2f facing;
		} prepare_jump;
		struct
		{
			bool immediate; /* Put the old weapon away without waiting for its animation. */
			bool silent; /* Skip the first-person put away animation. If the new weapon is drawn
				in this call, also skip its first-person draw animation, draw effect, body animation
				and draw delay. */
		} weapon_switch;
		struct
		{
			bool is_only_shown; /* Show the animated throw without spending a grenade. The network sends the release
				separately. */
			bool immediate; /* Skip the animation and supply origin and direction for release. Ignore is_only_shown. */
			byte unknown06[2];
			point3f origin;
			vector3f direction;
		} throw_grenade;
		/* A melee blow whose animation events deal area damage. Variants 0 to 3 select the animation unless
		   a rising or airborne attack takes precedence. Rising wins over airborne. */
		struct
		{
			short animation_variant;
			bool has_melee_facing;
			byte unknown07;
			vector3f facing;
		} melee_animation;
		/* Open or close, as a vehicle does for its riders. On success, finish_immediately equal to 1 finishes matching
		   animations on the unit and its immediate children. Otherwise, should_hold_animation
		   equal to 1 pauses the unit's playing transition, base and slow movement channels. */
		struct
		{
			byte finish_immediately;
			byte should_hold_animation;
		} playback_options;
		/* Leave a seat. After an animated exit, a biped requests idle if hurried and airborne otherwise.
		   Both add the animation's motion to the rider's velocity.
		   Vehicles and immediate exits skip the animation. */
		struct
		{
			bool hurried;
		} dismount;
		/* Throw a rider out of its seat, as a boarder does with the one it replaces. Animated ejection saves
		   request_death. Immediate ejection uses the previously saved value. */
		struct
		{
			bool request_death;
			bool eject_immediately;
		} vehicle_ejection;
		/* Start planting the primary weapon. With has_facing, an unattached unit turns
		   toward a nonzero horizontal direction in facing when the animation starts. */
		struct
		{
			bool has_facing;
			byte unknown5[3];
			vector3f facing;
		} weapon_deployment;
		/* An impulse requests one animation. mode sets the time of the blend (_impulse_blend_short,
		   _impulse_blend_long or none). Overlays can block a blend and base animations
		   can add one. On success, an unattached unit turns toward facing_bits if has_impulse_facing is set. */
		struct
		{
			char mode;
			byte unknown5[3];
			long animation;
			bool has_impulse_facing;
			byte unknownd[3];
			long facing_bits[k_unit_impulse_facing_components]; /* The two horizontal components, as the bits of reals. */
		} animation_impulse;
		/* Take cover or look out of it. The sides in cover_mode (_cover_pose_right and so on) select a pose at the
		   given point and facing. _cover_from_pose and switches between cover and peeking use the current animation
		   to select the matching pose in place, without changing the unit's facing. */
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
		/* A melee attack starts with _melee_strike or _melee_lunge. After the first or second
		   strike, _melee_strike continues the combo and other modes request recovery.
		   Any mode follows a lunge with a strike. The attack's timer requests _melee_follow_up. */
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
		/* The player taking the unit's primary weapon, possibly for nothing in return. */
		struct
		{
			long player_index;
		} weapon_trade;
		/* The flipper supplies the vehicle's damage owner. NONE leaves it unowned. */
		struct
		{
			long flipper_index;
		} vehicle_flip;
		/* Start to climb at the point, facing the given way. An immediate climb skips the entry animation. */
		struct
		{
			point3f point;
			point2f facing;
			byte immediate;
		} vertical;
		/* Try _animation_enter, then _animation_idle in animation_mode_name.
		   mode is an e_unit_pose from unit_request_dispatch.h. On success, save its low 16 bits as pose_mode
		   in the unit's action block. */
		struct
		{
			long mode;
			long animation_mode_name;
		} named_pose;
		/* Strike a target in front of the unit with an upward blow aimed in the direction of mode (_smash_ahead,
		   _smash_left or _smash_right). Vaulting and climbing onto an obstacle use positioned_pose. */
		struct
		{
			union
			{
				short mode;
				byte mode_byte;
			};
			byte unknown06[2];
			long target_index;
		} smash_obstacle;
		/* Destination for a leap out of a pose. */
		struct
		{
			union
			{
				point3f target;
				vector3f target_vector;
			};
		} leap;
		/* Hold a unit that a swarm creature took over in its pose for a while after its revival.
		   Variant 0 or 1 selects the revival hold and its required turning marker.
		   A nonpositive duration selects two seconds. */
		struct
		{
			short hold_ticks;
			short animation_variant;
		} revival;
		/* Request one squad member at the selected starting location.
		   A living vehicle tries to spawn it when the timer reaches zero.
		   A zero-tick delay never triggers a spawn. */
		struct
		{
			union
			{
				short squad_index;
				word squad_index_bits;
			};
			union
			{
				word starting_location_index; /* Among the squad's starting locations in the scenario. */
				short signed_starting_location_index;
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
CHECK_OFFSET(s_unit_request, smash_obstacle.mode, 0x4);
CHECK_OFFSET(s_unit_request, smash_obstacle.mode_byte, 0x4);
CHECK_OFFSET(s_unit_request, smash_obstacle.target_index, 0x8);
CHECK_OFFSET(s_unit_request, leap.target, 0x4);
CHECK_OFFSET(s_unit_request, leap.target_vector, 0x4);
CHECK_OFFSET(s_unit_request, revival.hold_ticks, 0x4);
CHECK_OFFSET(s_unit_request, revival.animation_variant, 0x6);
CHECK_OFFSET(s_unit_request, squad_spawn.squad_index, 0x4);
CHECK_OFFSET(s_unit_request, squad_spawn.squad_index_bits, 0x4);
CHECK_OFFSET(s_unit_request, squad_spawn.starting_location_index, 0x6);
CHECK_OFFSET(s_unit_request, squad_spawn.signed_starting_location_index, 0x6);
CHECK_OFFSET(s_unit_request, perch_pose.animation_variant, 0x4);
CHECK_OFFSET(s_unit_request, perch_pose.point, 0x8);
CHECK_OFFSET(s_unit_request, perch_pose.facing, 0x14);

/* Run the handler and return true if it accepts the request. Wake a sleeping unit and its parents first.
   Record the result for the local player controlling the unit after the request.
   An immediate grenade throw returns false even when it releases the grenade. */
bool unit_request_dispatch(long unit_index, s_unit_request *request);

/* Send a request with all argument bytes zero and return true if its handler accepts it.
   Pass the handler's result through unchanged. */
bool unit_request_by_type(long unit_index, long type);

#endif
