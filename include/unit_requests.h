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
			short unknown4;
			bool unknown6;
		} type1a;
		struct
		{
			bool unknown4;
			bool unknown5;
		} type17;
		struct
		{
			bool unknown4;
		} type1d;
		struct
		{
			bool unknown4;
		} type20;
		struct
		{
			bool has_vector;
			byte unknown5[3];
			vector3f vector;
		} type35;
		struct
		{
			byte mode;
			byte unknown5[3];
			long animation;
			bool field_x4d3867;
			byte unknownd[3];
			long target[2];
		} type19;
		struct
		{
			point3f point;
			vector3f facing;
			short unknown1c;
		} type25;
		struct
		{
			short unknown4;
			byte unknown6[2];
			point3f point;
			vector3f vector;
		} type2d;
		struct
		{
			long object_index;
			short seat_index;
			bool unknowna;
			bool unknownb;
		} type1c;
		struct
		{
			short mode;
			byte flags;
			byte unknown7;
			long target_index;
		} type1b;
		byte arguments[0x20 - 0x4];
	};
};

bool unit_request_dispatch(long unit_index, s_unit_request *request);
/* a request with no arguments */
bool unit_request_by_type(long unit_index, long type);

#endif
