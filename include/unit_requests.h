/* The request that makes a unit act, and the calls that send one. The request types and their handlers are in
   unit_request_dispatch.cpp. */

#ifndef UNIT_REQUESTS_H
#define UNIT_REQUESTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A request to a unit (0x20 bytes): its type, an index in g_unit_request_definition_table, and the
   arguments that this type takes. */
struct s_unit_request
{
	long type;
	union
	{
		/* type 0x1a; the variant (0 to 3) picks the strike */
		struct
		{
			short animation_variant;
			bool has_melee_facing;
		} melee_animation;
		/* For types 0x17 and 0x18, finish_immediately finishes matching animations on the unit and
		   its children at once. Types 8, 9 and 0x12 also read a flag here. Type 0x13 ignores it. */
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
			byte mode;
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
		byte arguments[0x20 - 0x4];
	};
};

/* sends a request; returns whether the unit performs it */
bool unit_request_dispatch(long unit_index, s_unit_request *request);
/* a request with no arguments */
bool unit_request_by_type(long unit_index, long type);

#endif
