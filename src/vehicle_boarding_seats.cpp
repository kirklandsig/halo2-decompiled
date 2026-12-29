// @flags /O2 /arch:SSE /Gr
// An actor's boarding behavior checks whether it can take a boarding seat and chooses the best one.
// A boarding seat may target one occupied seat or serve any other seat on the vehicle.

#include "base_definitions.h"
#include "slot_handler.h"
#include "vehicle_boarding_seats.h"
#include "actor_behavior_vehicle_enter.h"
#include "object_tag_definitions.h"

#define k_untargeted_boarding_score_scale 0.5f

// Returns the best boarding seat the actor can enter for target_seat_index, or NONE. Only seats with entry
// animations count. With vertical set, the score uses the full distance to the entry point. Otherwise it uses
// the shorter horizontal distance to the entry point or seat marker. A general boarding seat gets half its
// score, including any steering and weapon control bonuses. Equal scores favor the first seat in the tag.
// @retail 0x1bf890
short vehicle_choose_boarding_seat(long actor_index, long object_index, short target_seat_index, bool vertical)
{
	s_unit_definition *tag =
		(s_unit_definition *)g_tag_instances[object_get(object_index)->tag_index & k_tag_index_mask].bytes;
	real best_score = 0.0f;
	short result = NONE;
	for (short i = 0; i < tag->unit.seats.count; i++)
	{
		if (i != target_seat_index)
		{
			s_unit_seat_definition *seat = &((s_unit_seat_definition *)tag->unit.seats.address)[i];
			if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) &&
				(seat->boarding_target_seat == target_seat_index || seat->boarding_target_seat == NONE))
			{
				s_seat_approach_result approach;
				if (actor_score_seat_approach(actor_index, object_index, i, false, false, vertical, &approach))
				{
					if (seat->boarding_target_seat == NONE)
						approach.score *= k_untargeted_boarding_score_scale;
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

// Tells whether the actor can take a boarding seat for target_seat_index or a general boarding seat.
// The availability test skips the entry animation and score checks.
// @retail 0x1bf7f0
bool vehicle_has_boarding_seat(long actor_index, short target_seat_index, long object_index)
{
	s_unit_definition *tag =
		(s_unit_definition *)g_tag_instances[object_get(object_index)->tag_index & k_tag_index_mask].bytes;
	bool result = false;

	for (short i = 0; i < tag->unit.seats.count; i++)
	{
		if (i != target_seat_index)
		{
			s_unit_seat_definition *seat = &((s_unit_seat_definition *)tag->unit.seats.address)[i];

			if (TEST_FIELD_BIT(seat->flags.is_boarding_seat) &&
				(seat->boarding_target_seat == target_seat_index || seat->boarding_target_seat == NONE) &&
				actor_can_take_seat(actor_index, object_index, i, false))
			{
				result = true;
				break;
			}
		}
	}
	return result;
}
