// @flags /O2 /arch:SSE /Gr
/* The seats from which an actor can board a vehicle that someone else sits in: whether there is one for a
   given seat, and which is the best. The boarding behavior of the actors asks both. */

#include "base_definitions.h"
#include "slot_handler.h"

struct s_seat_flags
{
	dword unknown0 : 11;
	dword is_boarding_seat : 1;
	dword unknown12 : 20;
};

/* A seat in a vehicle's tag (0xb0 bytes). boarding_target_seat_index is the seat that a boarding seat belongs
   to, or NONE if it belongs to no seat in particular. */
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

/* actor_score_seat_approach records where to enter and how well the actor faces the seat. */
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

// Returns the best boarding seat the actor can enter for seat_index, or NONE. Seats without a specific
// target score half. With vertical, the score uses 3D distance to the entry point. Otherwise it uses
// the shorter horizontal distance to the entry point or the seat marker.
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

// Tells whether the actor can take any boarding seat that belongs to seat_index or to no seat in particular.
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
