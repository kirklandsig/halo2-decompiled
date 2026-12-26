/* The simulation queues events for remote machines and sends each view the player and actor controls it needs. */

#ifndef SIMULATION_EVENT_QUEUE_H
#define SIMULATION_EVENT_QUEUE_H

#include "base_definitions.h"

struct s_event_distribution;
class c_simulation_world_state;
struct s_simulation_controller;
struct s_player_action;

/* Copies size bytes of payload for established views selected by machine_mask (NONE selects all).
   entities holds zero to two simulation handles, with NONE for an absent entity. The event can delay
   their deletion. timeout is in milliseconds or NONE. Nothing stays queued without recipients or
   if allocation fails. */
void __fastcall simulation_event_send_to_machines(
	s_event_distribution *distribution, long type, long entity_count, const long *entities,
	dword machine_mask, long size, const void *payload, long timeout);

/* Sends the selected actors' controls to all distributed clients. input has one s_unit_control_input
   per actor slot, including slots skipped by the mask. In each view the actor slots follow the players. */
void __fastcall simulation_world_distribute_actor_controls(
	c_simulation_world_state *world, dword mask, const byte *input);

/* Sends each selected player's controls to all distributed clients except that player's machine.
   input has one s_player_action per player slot, including slots skipped by the mask.
   Players without units are left out. */
void __fastcall simulation_world_distribute_player_controls(
	c_simulation_world_state *world, dword mask, const byte *input);

/* Local clients and send-only controllers cache the action and queue controls if an authority view
   exists. Only local clients also queue motion, for their unit on foot or the vehicle they drive.
   Other modes cache the action at network precision. */
void __fastcall simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input);

#endif
