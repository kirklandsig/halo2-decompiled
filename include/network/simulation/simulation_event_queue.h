/* Sends events and controls to the other machines of a distributed game. A view is the connection to one of these
   machines. Each view gets the events meant for its machine and the player and actor controls it needs. An actor is
   a character run by the AI. For events, start with simulation_event_send_to_machines. For controls, start with
   simulation_controller_set_action, which also stores a player's action for the tick. */

#ifndef SIMULATION_EVENT_QUEUE_H
#define SIMULATION_EVENT_QUEUE_H

#include "base_definitions.h"

struct s_event_distribution;
class c_simulation_world_state;
struct s_simulation_controller;
struct s_player_action;

/* Queues an event with a copy of size bytes of payload for the established views selected by machine_mask (NONE
   selects all). type is an e_simulation_event. entities holds zero to two entity identifiers, with NONE for an
   absent entity. The event can delay their deletion. timeout is the longest time that the event may wait, in
   milliseconds. With NONE it waits until it is delivered or until one of the views still finds it irrelevant
   after the configured expiry time, which ends it for all views. Nothing stays queued without recipients
   or if allocation fails. */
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

/* Stores a player's action for this tick and, on a client, queues it for the host. In the modes _control_local_client
   and _control_send_only the action is kept as it is, and controls are queued if there is a view of the host.
   Only a local client also queues motion, for the unit on foot or the vehicle it drives.
   Other modes store the action at network precision. */
void __fastcall simulation_controller_set_action(s_simulation_controller *controller, s_player_action *input);

#endif
