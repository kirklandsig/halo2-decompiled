/* Check how the game brings riders into the next part of a level. A rider keeps the vehicle if it fits,
   tries on foot if it does not, and waits if neither place is clear. */

#include "game.h"

bool vehicle_can_relocate_with_player(long) { return true; }

enum { k_place_on_foot = 8, k_place_for_vehicles = 9 };

/* Regroup the rider with player 0, who is on foot. The vehicle is to go to k_place_for_vehicles,
   and a rider without it to k_place_on_foot. */
static void try_relocating_rider(long rider)
{
	point3f on_foot = { k_place_on_foot, 0.0f, 0.0f }, for_vehicles = { k_place_for_vehicles, 0.0f, 0.0f };
	player_relocate_on_bsp_switch(HANDLE(rider), HANDLE(0), &on_foot, &for_vehicles);
}

static void a_rider_with_and_without_room()
{
	for (long players = 2; players <= 4; ++players)
	{
		long rider = players - 1;
		campaign_begin(players);
		ride(rider, true);
		try_relocating_rider(rider);
		check(place_of(MACHINE) == k_place_for_vehicles && object_get_root(HANDLE(rider)) == HANDLE(MACHINE),
			"a vehicle with room takes its rider along", 4, players);

		campaign_begin(players);
		ride(rider, true);
		blocked = 1 << k_place_for_vehicles;
		try_relocating_rider(rider);
		check(!players_without_unit() && place_of(rider) == k_place_on_foot &&
			object_get_root(HANDLE(rider)) == HANDLE(rider),
			"without room for the vehicle the rider goes on foot", 4, players);
	}
}

/* With both destinations blocked, the game keeps the rider's unit
   for respawn. The player returns on the next tick after space opens. */
static void no_room_at_all()
{
	campaign_begin(4);
	ride(2, true);
	blocked = 1 << k_place_for_vehicles | 1 << k_place_on_foot;
	try_relocating_rider(2);
	check(players_without_unit() == 1 << 2 && PLAYER(2)->kept_unit_index == HANDLE(2),
		"without any room the unit is kept");
	blocked = 0;
	tick();
	check(!players_without_unit(), "and returns with the next tick");
}

void campaign_test()
{
	a_rider_with_and_without_room();
	no_room_at_all();
}
