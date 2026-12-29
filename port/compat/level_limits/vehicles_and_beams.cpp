// Tests that the game loads a level with too many points on a vehicle or sprites in a beam of light.
// It keeps up to 16 hover points and 16 friction points per vehicle and 256 sprites per strip.
// The friction points are the wheels and other ground contacts, and contact_count is their number.
// A beam is made of strips of sprites.
// The numbers change in memory as the level loads.

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "made_level.h"

static s_vehicle_physics_definition *loaded_vehicle(void)
{
	return vehicle_physics(in_the_game(made_data.vehicle));
}

static void port_test(void)
{
	s_vehicle_physics_definition *physics = vehicle_physics(made_data.vehicle);
	s_light_beam_group *strip, *made_strip = &made_data.strips[0];

	make_level();
	strip = in_the_game(made_strip);
	limit_check(loads() && told == 0, "16 points, 16 wheels and 256 sprites fit");
	limit_check(loaded_vehicle()->hover_point_count == 16 && loaded_vehicle()->contact_count == 16 && strip->point_count == 256,
		"their numbers stay as they are");

	physics->hover_point_count = MADE_POINTS;
	limit_check(loads() && loaded_vehicle()->hover_point_count == 16 && told == 1, "of 24 points 16 stay, and the game says so");
	physics->contact_count = MADE_POINTS;
	limit_check(loads() && loaded_vehicle()->contact_count == 16 && told == 2, "so it is with 24 wheels");
	physics->contact_count = physics->hover_point_count = -3;
	limit_check(loads() && loaded_vehicle()->contact_count == 0 && loaded_vehicle()->hover_point_count == 0,
		"a number below zero counts as none");

	made_strip->point_count = MADE_SPRITES;
	made_strip->positions.count = 5;
	limit_check(loads() && strip->point_count == 256 && strip->positions.count == 5, "of 300 sprites 256 are drawn");
	made_strip->positions.count = MADE_SPRITES;
	limit_check(loads() && strip->positions.count == 256, "if each has a place of its own, the first 256 places count");
	limit_check(player_told == 0, "the player goes on without a message");

	physics->contact_count = 3;
	physics->friction_points = (s_friction_point_definition *)(made_memory + LEVEL_ROOM);
	limit_check(loads() && told > 0 && loaded_vehicle()->contact_count == 0,
		"a wheel array past the end of the level data counts as empty");
	physics->contact_count = 0;
	made_data.beam.groups.address = NULL;
	limit_check(loads() && told > 0 && in_the_game(&made_data.beam)->groups.count == 0,
		"a missing list of beam sprites also counts as empty");
	made_data.tags[BEAM_TAG].address = NULL;
	limit_check(loads() && told > 0 && player_told == 0 && in_the_game(made_data.tags)[BEAM_TAG].address,
		"a beam that is not there at all has none either");
}
