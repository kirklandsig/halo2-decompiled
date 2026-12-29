# Keeping the machines of one game in step

A tick is one step of the game's clock. The machines of a network game share it in one of two ways.
In a synchronous game, the host sends the players' input for every tick, and each machine runs the whole game from it.
In a distributed game, the host decides what happens and sends the others changes.
All seven types of multiplayer game are distributed ([`game_variant_get_simulation_kind`](../session_states.cpp)).
An entity is something that the machines of a distributed game keep alike, such as a vehicle or the score.
An event happens once, such as a shot. A view is the record of one other machine: a client has one of the host, the host one of each client.

## How it works

1. **The role.** At the start of a map [`simulation_world_initialize`](simulation_entity_table.cpp) sets what this machine is: alone, a host
   or a client. Every frame [`simulation_update`](simulation_world_and_updates.cpp) runs
   [`simulation_watcher_update`](simulation_session_tracking.cpp), which follows the session's machines and changes of host.
2. **A machine joins.** [`simulation_world_advance_view_join`](simulation_world_and_updates.cpp) brings it up to date. In a synchronous game that is
   under way, it gets a compressed saved game and the ticks after it
   ([`simulation_view_start_sending_state`](simulation_remote_machine_view.cpp)). In a distributed game it gets the entities.
3. **A tick begins.** [`simulation_get_next_tick_update`](simulation_world_and_updates.cpp) fills an `s_simulation_block_data` with the
   controls and the players who come or go. A synchronous client takes the block from its queue instead. It compares the number of the tick,
   the time and the random seed with its own, and halts its game if they differ.
4. **A tick ends.** [`simulation_distribute_tick_update`](simulation_world_and_updates.cpp) counts the tick and, on the host, sends it.
   Synchronous clients get the players' input and the changes of players and machines. Distributed clients get the controls of players and AI
   characters.

### In a distributed game

- **Changes.** When an object changes, the host marks fields of its entity. Once a frame
  [`entry_table_flush_updates`](simulation_entity_table.cpp) collects the marked fields, and
  [`replication_table_mark`](replication_entity_table.cpp) notes them for every client.
- **Events.** [`simulation_event_send_to_machines`](simulation_event_queue.cpp) queues one event for several machines.
  A client also asks the host for actions this way, such as turning a vehicle over.
- **Packets.** [`c_replication_packet_client::write_packet`](replication_entity_channel.cpp) ranks events, entity changes and controls for one
  machine and takes the most important first until the packet is full. [simulation_relevance.cpp](simulation_relevance.cpp) rates an update by
  distance and view.
- **Losses.** If a packet is lost, [`c_replication_entity_channel::packet_retired`](replication_entity_channel.cpp) sends its fields again,
  unless a later packet has them.
- **Arrival.** [`c_replication_packet_client::read_packet`](replication_packet_client.cpp) reads the packet. For an object,
  [`simulation_object_apply_state`](simulation_object_apply.cpp) applies the fields. If its place is wrong,
  [`simulation_object_choose_correction`](simulation_object_correction_choice.cpp) decides whether it stays, moves at once or is steered
  there, and [`simulation_object_update_smoothing`](simulation_objects.cpp) hides the jump.

## Where to start

- [simulation_world_and_updates.cpp](simulation_world_and_updates.cpp) shows the ticks. [game_loop.cpp](../../main/game_loop.cpp) in
  [main](../../main/README.md) shows where a tick calls them.
- [simulation_types.h](../../../include/network/simulation/simulation_types.h) lists every kind of entity and event.
- [simulation_event_senders.cpp](simulation_event_senders.cpp) shows how the game reports an event. The note on
  [shattering](../../../docs/notes/shattering.md) follows one.
- [simulation_objects.cpp](simulation_objects.cpp) shows which parts of an object travel, and in how many bits.
- [simulation_controller_action.cpp](simulation_controller_action.cpp) shows where a remote player's input comes from.
- [network](../README.md) has the sessions and connections below all this.

## The files

### The world, the other machines and the ticks

| File | What it holds |
| --- | --- |
| [simulation_setup.cpp](simulation_setup.cpp) [.h](../../../include/network/simulation/simulation_setup.h) | Connects the simulation to network storage and registers entity and event types |
| [simulation_world_and_updates.cpp](simulation_world_and_updates.cpp) [.h](../../../include/network/simulation/simulation_world_and_updates.h) | Coordinates joins and host changes and builds, applies and distributes tick updates |
| [simulation_session_tracking.cpp](simulation_session_tracking.cpp) [.h](../../../include/network/simulation/simulation_session_tracking.h) | Keeps players, machines and views in step with session membership and host changes |
| [simulation_remote_machine_view.cpp](simulation_remote_machine_view.cpp) [.h](../../../include/network/simulation/simulation_remote_machine_view.h) | Brings joining machines up to date and exchanges ticks, actions and match results |
| [simulation_view_construct.cpp](simulation_view_construct.cpp) [.h](../../../include/network/simulation/simulation_view_construct.h) | Clears the connection callback and join queue of a new view |
| [ring_buffer.cpp](ring_buffer.cpp) | Queues the saved game and the ticks after it for a joining machine, wrapping at the end |
| [ring_buffer_record.h](../../../include/network/simulation/ring_buffer_record.h) | Circular buffer record and calls for queuing game state for joining machines |
| [simulation_player_updates.cpp](simulation_player_updates.cpp) [.h](../../../include/network/simulation/simulation_player_updates.h) | Applies membership and settings changes and reserves slots for returning players |
| [simulation_update_encoding.cpp](simulation_update_encoding.cpp) [.h](../../../include/network/simulation/simulation_update_encoding.h) | Encodes ticks and validates actions, roster changes, sequence numbers and game time |
| [simulation_update_compare.cpp](simulation_update_compare.cpp) | Checks player masks and copies close action values until the first mismatch |
| [simulation_map_dispose.cpp](simulation_map_dispose.cpp) [.h](../../../include/network/simulation/simulation_map_dispose.h) | Disconnects the watcher, releases the world and closes unfinished results unless restarting |

### Entities and their state

| File | What it holds |
| --- | --- |
| [simulation_entity_table.cpp](simulation_entity_table.cpp) [.h](../../../include/network/simulation/simulation_entity_table.h) | Starts the world, keeps the entities' data and exchanges their creations, updates and deletions |
| [simulation_entity_create.cpp](simulation_entity_create.cpp) [.h](../../../include/network/simulation/simulation_entity_create.h) | Creates and deletes entities, marks their changes and selects event recipients |
| [simulation_entity_identifier.cpp](simulation_entity_identifier.cpp) [.h](../../../include/network/simulation/simulation_entity_identifier.h) | Writes a slot number and generation to distinguish successive occupants of a slot |
| [simulation_entity_object.cpp](simulation_entity_object.cpp) [.h](../../../include/network/simulation/simulation_entity_object.h) | Finds an entity's local object and rejects stale identifiers |
| [simulation_relevance.cpp](simulation_relevance.cpp) [.h](../../../include/network/simulation/simulation_relevance.h) | Rates updates by distance, viewing direction, zoom and which unit the observer controls |
| [simulation_update_minimum_size.cpp](simulation_update_minimum_size.cpp) [.h](../../../include/network/simulation/simulation_update_minimum_size.h) | Estimates the bits of the smallest waiting part of an update |
| [flags_writer.cpp](flags_writer.cpp) [.h](../../../include/network/simulation/flags_writer.h) | Marks fields that fit in an update and backs out those that overflow |
| [simulation_position_encoding.cpp](simulation_position_encoding.cpp) [.h](../../../include/network/simulation/simulation_position_encoding.h) | Packs positions and machine lists and tries to keep rounded positions inside the world |

### Events and their recipients

| File | What it holds |
| --- | --- |
| [simulation_event_queue.cpp](simulation_event_queue.cpp) [.h](../../../include/network/simulation/simulation_event_queue.h) | Queues one event for multiple recipients and copies controls into their views |
| [simulation_event_senders.cpp](simulation_event_senders.cpp) [.h](../../../include/network/simulation/simulation_event_senders.h) | Sends action requests to the host and reports gameplay events to selected machines |
| [simulation_event_dispatch_and_controls.cpp](simulation_event_dispatch_and_controls.cpp) [.h](../../../include/network/simulation/simulation_event_dispatch_and_controls.h) | Routes received events and ranks, sends and receives controls and motion |
| [simulation_event_shots.cpp](simulation_event_shots.cpp) [.h](../../../include/network/simulation/simulation_event_shots.h) | Reports weapon fire, lock targets and projectile impacts on objects or the world |
| [simulation_item_events.cpp](simulation_item_events.cpp) [.h](../../../include/network/simulation/simulation_item_events.h) | Encodes item and device state and handles pickups, reloads, projectiles and match events |
| [simulation_damage_events_apply.cpp](simulation_damage_events_apply.cpp) | Applies damage and melee hits, plays surface effects and displays pickup messages |
| [weapon_fire_event.cpp](weapon_fire_event.cpp) | Replays shots and restores aim and lock targets for weapons fired by units |
| [projectile_object_impact_event.cpp](projectile_object_impact_event.cpp) | Plays a remote projectile impact at the struck object's hit node |
| [weapon_effect_event.cpp](weapon_effect_event.cpp) | Plays Assault bomb detonation and return effects reported by the host |

### Replication and packet delivery

| File | What it holds |
| --- | --- |
| [replication_packet_client.cpp](replication_packet_client.cpp) [.h](../../../include/network/simulation/replication_packet_client.h) | Routes received data and delivery reports to the channels for entities, events and controls |
| [replication_entity_table.cpp](replication_entity_table.cpp) [.h](../../../include/network/simulation/replication_entity_table.h) | Manages shared slots, links entities into groups and transfers ownership to a new host |
| [replication_entity_state.cpp](replication_entity_state.cpp) | Updates one recipient's active list and pending counts when an entity changes state |
| [replication_entity_channel.cpp](replication_entity_channel.cpp) [.h](../../../include/network/simulation/replication_entity_channel.h) | Builds each packet, ranks entity changes and tracks them through delivery or loss |
| [replication_entity_messages.cpp](replication_entity_messages.cpp) | Writes and applies creations, updates and deletions of individual and linked entities |
| [replication_event_channel.cpp](replication_event_channel.cpp) | Ranks outgoing events, retries lost ones and dispatches those received. Allocates the network's memory |
| [replication_sender_reset.cpp](replication_sender_reset.cpp) [.h](../../../include/network/simulation/replication_sender_reset.h) | Discards queued and unconfirmed events and releases their references to entities |

### Player and actor controls

| File | What it holds |
| --- | --- |
| [simulation_controller_action.cpp](simulation_controller_action.cpp) [.h](../../../include/network/simulation/simulation_controller_action.h) | Gets fresh remote actions and reuses the last input until it expires |
| [simulation_control_packets.cpp](simulation_control_packets.cpp) [.h](../../../include/network/simulation/simulation_control_packets.h) | Packs players' controls, rebuilds actors' and collects and applies player motion |
| [simulation_control_from_actor.cpp](simulation_control_from_actor.cpp) [.h](../../../include/network/simulation/simulation_control_from_actor.h) | Packs actor movement, aim, zoom and weapon activity into the player control format |
| [simulation_control_to_action.cpp](simulation_control_to_action.cpp) [.h](../../../include/network/simulation/simulation_control_to_action.h) | Rebuilds remote player actions including weapon triggers, dry fire and aim targets |
| [simulation_control_relevance.cpp](simulation_control_relevance.cpp) | Sets how often to send unit controls according to distance and viewing direction |
| [simulation_player_control_encoding.cpp](simulation_player_control_encoding.cpp) [.h](../../../include/network/simulation/simulation_player_control_encoding.h) | Packs and checks controls, targets and motion and steers objects toward reported positions |

### Objects and motion

| File | What it holds |
| --- | --- |
| [simulation_objects.cpp](simulation_objects.cpp) [.h](../../../include/network/simulation/simulation_objects.h) | Encodes common object fields, smooths motion and assigns units to players or actors |
| [simulation_object_entities.cpp](simulation_object_entities.cpp) [.h](../../../include/network/simulation/simulation_object_entities.h) | Handles object creation and removal, device movement, ammunition changes and projectile impacts |
| [simulation_object_changes.cpp](simulation_object_changes.cpp) | Collects object changes and compares saved states at the precision used for transmission |
| [simulation_object_apply.cpp](simulation_object_apply.cpp) | Applies received motion, vitality, damage and joint changes to local objects |
| [simulation_object_correction_choice.cpp](simulation_object_correction_choice.cpp) [.h](../../../include/network/simulation/simulation_object_correction_choice.h) | Chooses whether to ignore a position, move there at once or steer toward it |
| [simulation_object_motion.cpp](simulation_object_motion.cpp) [.h](../../../include/network/simulation/simulation_object_motion.h) | Applies motion immediately or steers objects toward their reported positions through physics |
| [simulation_object_definition_default.cpp](simulation_object_definition_default.cpp) | Accepts existing objects unchanged by default when a client becomes host |
| [simulation_unit_entity_update.cpp](simulation_unit_entity_update.cpp) | Creates remote bipeds and exchanges appearance, team, control, seating, aim and inventory changes |
| [simulation_vehicle_entity.cpp](simulation_vehicle_entity.cpp) [.h](../../../include/network/simulation/simulation_vehicle_entity.h) | The vehicle type, and how any object is created on another machine |
| [simulation_unit_events.cpp](simulation_unit_events.cpp) [.h](../../../include/network/simulation/simulation_unit_events.h) | Updates units, players and breakable surfaces and encodes events such as damage, pickups and tricks |
| [breakable_surface_groups.cpp](breakable_surface_groups.cpp) [.h](../../../include/network/simulation/breakable_surface_groups.h) | Tells which breakable surfaces are whole and groups them into entities of 32 |

### Multiplayer rules and scores

| File | What it holds |
| --- | --- |
| [game_engine_entity_definitions.cpp](game_engine_entity_definitions.cpp) [.h](../../../include/network/simulation/game_engine_entity_definitions.h) | Packs, reads and applies updates to multiplayer rules, scores and statistics |
| [game_engine_state_sync.cpp](game_engine_state_sync.cpp) [.h](../../../include/network/simulation/game_engine_state_sync.h) | Writes and reads shared match fields and checks team assignments |
| [game_engine_shared_updates.cpp](game_engine_shared_updates.cpp) | Builds and applies the match updates shared by Slayer and Oddball |
| [multiplayer_player_replication.cpp](multiplayer_player_replication.cpp) | Collects player changes and always includes a requested death marker |

### Records and declarations

| File | What it holds |
| --- | --- |
| [simulation_view_records.h](../../../include/network/simulation/simulation_view_records.h) | The world, remote views, player rosters, actor controls and queued ticks |
| [simulation_types.h](../../../include/network/simulation/simulation_types.h) | Type numbers for the entities and events in the simulation registry |
| [simulation_world_entities.h](../../../include/network/simulation/simulation_world_entities.h) | The registry of entity definitions, which tells whether an entity stands for a game object |
| [entity_relevance.h](../../../include/network/simulation/entity_relevance.h) | Call to determine an entity's update priority and frequency for a set of observers |
| [event_definitions.h](../../../include/network/simulation/event_definitions.h) | Methods for rating, encoding, decoding and applying each kind of event |
| [simulation_control.h](../../../include/network/simulation/simulation_control.h) | Player and actor control packets and the motion of a player's unit or vehicle |
| [simulation_aim_target.h](../../../include/network/simulation/simulation_aim_target.h) | Local and transmitted aim targets and calls to convert between them |
| [simulation_object_state.h](../../../include/network/simulation/simulation_object_state.h) | State records and update flags for objects, items, devices and weapons |
| [item_and_device_entities.h](../../../include/network/simulation/item_and_device_entities.h) | Creation records and replication methods for items, projectiles, weapons and devices |
| [unit_player_and_surface_entities.h](../../../include/network/simulation/unit_player_and_surface_entities.h) | Records and calls for replicating units, multiplayer players and breakable surfaces |
| [player_update_fields.h](../../../include/network/simulation/player_update_fields.h) | Names the fields of a player's multiplayer state that the host can send in an update |
| [game_engine_globals_update.h](../../../include/network/simulation/game_engine_globals_update.h) | Shared match update and call to send team assignments, round state and clock |
| [network_heap.h](../../../include/network/simulation/network_heap.h) | Call to allocate from the heap that events, entities and parts of network messages share |
| [message_checks.h](../../../include/network/simulation/message_checks.h) | Checks object, node and event numbers from other machines before use (PC version only) |
