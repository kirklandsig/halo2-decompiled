/* port: the network part of the game, for the whole-game tests that load no
   map (system_link_test.cpp, whose head comment says what it is;
   online_service_test.cpp): its start and its frames, by the game's own calls in
   the game's order. */
#ifndef PORT_ONLINE_SYSTEM_LINK_TEST_NETWORK_H
#define PORT_ONLINE_SYSTEM_LINK_TEST_NETWORK_H

#include "base_definitions.h"
#include "globals.h"
#include "game_startup.h"
#include "game_subsystem_callbacks.h"
#include <xtl.h>
#include <float.h>
#include "system_link_test_host.h"

class c_packet_link;

/* the game's functions, declared as their files define them */
void physical_memory_reserve_game_range(void);
void async_queue_start(void);
void game_state_allocate_storage(void);
void network_link_receive(c_packet_link *link);
void network_update_services(void);
void simulation_update(void);
void network_session_manager_update(void);
void network_send_frame_updates(void);
extern c_packet_link *g_network_packet_transport;
extern bool g_network_subsystems_running;

/* how many of the game's subsystems are started, the first ones in their order.
   The last of these is the simulation world, which the network's frame reads */
enum { subsystems_started = 24 };

static void start_the_network(void)
{
	physical_memory_reserve_game_range();
	XMountSecondaryUtilityDrive();
	_control87(k_game_x87_control, k_game_x87_control_mask);
	async_queue_start();
	game_state_allocate_storage();
	for (int i = 0; i < subsystems_started; i++)
		g_game_subsystem_callback_table[i].initialize();
}

/* the network's part of a frame of the game (main_loop_run_frame 0x12b450) */
static void network_frame(void)
{
	if (g_network_subsystems_running)
	{
		g_network_time_is_fixed = true;
		g_network_time_fixed_value = GetTickCount();
		network_link_receive(g_network_packet_transport);
		g_network_time_is_fixed = false;
		g_network_time_fixed_value = GetTickCount();
	}
	network_update_services();
	simulation_update();
	network_session_manager_update();
	network_send_frame_updates();
}

enum { FRAME_MS = 16 };		/* about 60 frames a second */

/* frames, about 60 a second, for milliseconds */
static void network_frames(unsigned int milliseconds, void (*frame)(void) = network_frame)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		frame();
		port_link_test_sleep(FRAME_MS);
	}
}

#endif
