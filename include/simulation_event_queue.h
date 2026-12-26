/* The simulation queues events for remote machines and sends each view the player and actor controls it needs. */

#ifndef SIMULATION_EVENT_QUEUE_H
#define SIMULATION_EVENT_QUEUE_H

#include "base_definitions.h"

struct s_event_distribution;
class c_simulation_world_state;
struct s_simulation_controller;
struct s_player_action;

/* Copies size bytes of payload for established views selected by machine_mask. The timeout is in
   milliseconds or NONE. Events can hold up deletion of up to two referenced entities. No event remains
   queued if there are no recipients or allocation fails. */
void __fastcall simulation_event_send_to_machines(
	s_event_distribution *distribution, long type, long entity_count, const long *entities,
	dword machine_mask, long size, const void *payload, long timeout);

/* Hands the controls of the actors in the mask to the views of all clients of a distributed game. input
   has a control state of 0x7c bytes for each actor. In a view, the actors come after the 16 players. */
void __fastcall simulation_world_distribute_actor_controls(
	c_simulation_world_state *world, dword mask, const byte *input);

/* Hands the controls of the players in the mask to the views of the clients of a distributed game, except
   to the player's own machine. input has an action of 0x5c bytes for each player. A player without a
   unit is left out. */
void __fastcall simulation_world_distribute_player_controls(
	c_simulation_world_state *world, dword mask, const byte *input);

/* Local clients and send-only controllers cache the action and queue controls for the authority if
   connected. Only local clients also queue motion. Other modes cache the action at network precision. */
void __fastcall simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input);

#endif
