// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"

/* the vehicle helpers of the slot types from 0x1bf990 */

struct s_seat_flags
{
	dword unknown0 : 11;
	dword is_boarding_seat : 1;
	dword unknown12 : 20;
};

/* a seat of a vehicle's tag (0xb0 bytes) */
struct s_vehicle_seat
{
	s_seat_flags flags;
	byte unknown04[0x3e - 0x4];
	short boarding_target_seat_index;
	byte unknown40[0xb0 - 0x40];
};

struct s_vehicle_tag
{
	byte unknown000[0x1c8];
	long seat_count;
	s_vehicle_seat *seats;
};

bool actor_can_take_seat(long actor_index, long object_index, short seat_index, bool ignore_reserved);

struct s_seat_approach_result
{
	point3f point;
	vector3f direction;
	real score;
	bool close;
	bool facing;
	bool approaching;
};

bool actor_score_seat_approach(long actor_index, long object_index, short seat_index, bool ignore_bonus,
	bool ignore_reserved, bool vertical, s_seat_approach_result *out);

// Returns the best boarding seat for the given seat, or -1; those tied to no seat count half.
// @retail 0x1bf890
short vehicle_choose_boarding_seat(long actor_index, long object_index, short seat_index, bool vertical)
{
	s_vehicle_tag *tag = (s_vehicle_tag *)g_tag_instances[object_get(object_index)->tag_index & 0xffff].bytes;
	real best_score = 0.0f;
	short result = NONE;
	for (short i = 0; i < tag->seat_count; i++)
	{
		if (i != seat_index)
		{
			s_vehicle_seat *seat = &tag->seats[i];
			if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) && (seat->boarding_target_seat_index == seat_index || seat->boarding_target_seat_index == NONE))
			{
				s_seat_approach_result approach;
				if (actor_score_seat_approach(actor_index, object_index, i, false, false, vertical, &approach))
				{
					if (seat->boarding_target_seat_index == NONE)
						approach.score *= 0.5f;
					if (approach.score > best_score)
					{
						best_score = approach.score;
						result = i;
					}
				}
			}
		}
	}
	return result;
}

/* whether the actor can take a seat of the vehicle other than seat_index
   (one tied to it, or to no seat) */
// @retail 0x1bf7f0
bool vehicle_has_boarding_seat(long actor_index, short seat_index, long object_index)
{
	s_vehicle_tag *tag = (s_vehicle_tag *)g_tag_instances[object_get(object_index)->tag_index & 0xffff].bytes;
	bool result = false;

	for (short i = 0; i < tag->seat_count; i++)
	{
		if (i != seat_index)
		{
			s_vehicle_seat *seat = &tag->seats[i];

			if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) && (seat->boarding_target_seat_index == seat_index || seat->boarding_target_seat_index == NONE) &&
				actor_can_take_seat(actor_index, object_index, i, false))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}
