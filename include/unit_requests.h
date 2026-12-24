/* UNIT_REQUESTS.H: the requests sent to a unit (src/unit_request_dispatch.cpp) */

#ifndef UNIT_REQUESTS_H
#define UNIT_REQUESTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* the request unit_request_dispatch passes to the actor's unit: its type, then
   arguments by type (0x20 bytes) */
struct s_unit_request
{
	long type;
	union
	{
		struct
		{
			short animation_variant;
			bool has_melee_facing;
		} melee_animation;
		struct
		{
			bool animation_variant;
			bool should_hold_animation;
		} playback_options;
		struct
		{
			bool animation_variant;
		} dismount;
		struct
		{
			bool animation_variant;
		} vehicle_ejection;
		struct
		{
			bool has_vector;
			byte unknown5[3];
			vector3f vector;
		} weapon_deployment;
		struct
		{
			byte mode;
			byte unknown5[3];
			long animation;
			bool has_impulse_facing;
			byte unknownd[3];
			long target[2];
		} animation_impulse;
		struct
		{
			point3f point;
			vector3f facing;
			short cover_mode;
		} cover_pose;
		struct
		{
			short animation_variant;
			byte unknown6[2];
			point3f point;
			vector3f vector;
		} perch_pose;
		struct
		{
			long object_index;
			short seat_index;
			bool skips_entry_animation;
			bool forces_seat_entry;
		} vehicle_entry;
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

bool unit_request_dispatch(long unit_index, s_unit_request *request);
/* a request with no arguments */
bool unit_request_by_type(long unit_index, long type);

#endif
