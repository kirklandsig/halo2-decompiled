# Keeping the machines of one game in step

For a System Link match, [`game_variant_get_simulation_kind`](../session_states.cpp) selects distributed play for all seven multiplayer types.
The host decides what happens and sends changes. The client runs its own ticks while it waits.
An entity is something that the machines of a distributed game keep alike, such as a vehicle or the score.
An event happens once, such as a shot. A view is the record of one other machine: a client has one of the host, the host one of each client.

In synchronous play the host sends input for each tick. It omits the flag to run the tick, so the client stalls
(see "Game types of your own" in [original faults](../../../docs/notes/original_faults.md)).

## From a frame to a tick in solo play

The simulation supplies the controls for each [tick](../../main/README.md), even with one machine.
Once per frame [`simulation_world_submit_local_actions`](simulation_world_and_updates.cpp) hands the
[player's action](../../players/README.md#how-it-works) to [`simulation_controller_set_action`](simulation_event_queue.cpp).
It packs the action into bits and unpacks it again. This gives local input the same precision as the actions sent in synchronous play.

For each running tick, [`simulation_world_collect_controls`](simulation_world_and_updates.cpp) calls
[`simulation_controller_get_action`](simulation_controller_action.cpp) to copy the stored action into the tick.
Two ticks in one frame can use the same action. [`player_action_update_latches`](../../players/player_lifecycle.cpp)
counts a held button such as the grenade button as one press.

## How it works

1. **The role.** At the start of a map [`simulation_world_initialize`](simulation_entity_table.cpp) sets what this machine is: alone, a host
   or a client. While the game is running and the simulation has not halted, [`simulation_update`](simulation_world_and_updates.cpp)
   calls [`simulation_watcher_update`](simulation_session_tracking.cpp) to follow the session's machines and
   [changes of host](../../../docs/notes/joining_games.md#host-election).
2. **A machine joins.** At the start, [`simulation_world_authority_update_joining`](simulation_world_and_updates.cpp)
   waits for the other machines. In the same file, `simulation_world_client_update_joining` waits for the host.
   At the [default limit of 60 seconds](../network_tuning_defaults.cpp), the host starts and a client still waiting disconnects.
   [Joining during play](#joining-during-play) brings one machine up to date while the others keep playing.
3. **A tick begins.** [`simulation_get_next_tick_update`](simulation_world_and_updates.cpp) fills an `s_simulation_block_data` with the
   controls and the changes of players and machines. A synchronous client takes the block from its queue instead.
   If the tick number, game time or random seed differs from its own, the client marks itself out of sync.
   `simulation_update` halts its game on the next check.
   [`simulation_apply_tick_update`](simulation_world_and_updates.cpp) applies the AI controls, machine changes and player changes in that order.
4. **A tick ends.** [`simulation_distribute_tick_update`](simulation_world_and_updates.cpp) advances the expected tick number.
   A synchronous host sends the players' input and the changes of players and machines. A distributed host queues AI controls
   for all clients and each player's controls for the other machines while that player has a unit.

### In a distributed game

- **A player jumps.** From the [button press](../../players/README.md#how-does-a-players-jump-work),
  [`simulation_control_from_player_action`](simulation_control_packets.cpp) sets `k_packet_jump`.
  [`simulation_controller_set_action`](simulation_event_queue.cpp) keeps the action for the client's own tick.
  It queues controls and any motion report only if it has a view of the host. [`simulation_controller_get_action`](simulation_controller_action.cpp)
  lets the client jump right away. It can reuse a remote player's cached input until it expires.
  [`simulation_write_player_control`](simulation_player_control_encoding.cpp) packs buttons,
  facing and movement. [`simulation_control_to_player_action`](simulation_control_to_action.cpp) restores the jump.
  [`c_control_replicator::write_item`](simulation_event_dispatch_and_controls.cpp) sends the player's position
  in a separate, optional motion report through [`simulation_write_player_motion`](simulation_player_control_encoding.cpp).
  On the host, [`simulation_world_collect_controls`](simulation_world_and_updates.cpp) checks the latest report.
  The host [queues the controls for the other clients](simulation_event_queue.cpp) in `simulation_world_distribute_player_controls`.
- **An object moves.** On the host [`object_set_placement`](../../objects/object_set_placement.cpp) marks position and orientation
  separately. Once a frame [`entry_table_flush_updates`](simulation_entity_table.cpp) asks what changed.
  [`simulation_object_collect_changes`](simulation_object_changes.cpp) compares the marked fields with the saved state.
  [`replication_table_mark`](replication_entity_table.cpp) marks the changes for each client.
- **On the wire.** [`replication_entity_write_update`](replication_entity_messages.cpp) writes the update code and
  [entity identifier](simulation_entity_identifier.cpp). [`simulation_object_write_update`](simulation_objects.cpp)
  writes presence bits and the fields that fit. [`simulation_write_position`](simulation_position_encoding.cpp)
  uses [16 bits per axis](../../../include/network/simulation/simulation_player_control_encoding.h) within the level section.
  Orientation uses forward and up. Linear and angular velocity each use direction and speed. An attached object follows its parent.
- **Events.** [`simulation_event_send_to_machines`](simulation_event_queue.cpp) queues one event for several machines.
  For weapon fire, see [who decides whether a shot hits](#who-decides-whether-a-shot-hits).
  A client also asks the host for actions this way, such as turning a vehicle over.
- **Packets.** [`c_replication_packet_client::write_packet`](replication_entity_channel.cpp) ranks events, entity changes and controls for one
  machine and tries the most important first. If one is too large, a smaller one can still go in the packet.
  [simulation_relevance.cpp](simulation_relevance.cpp) rates an update by distance and viewing direction.
- **Losses.** If a packet is lost, [`c_replication_entity_channel::packet_retired`](replication_entity_channel.cpp) marks its entity fields
  for sending again, except those already in a later packet still awaiting delivery or loss.
- **Arrival.** [`c_replication_packet_client::read_packet`](replication_packet_client.cpp) reads the packet. For an object,
  [`simulation_object_apply_state`](simulation_object_apply.cpp) applies the fields.
  On the host, [`simulation_player_apply_motion`](simulation_control_packets.cpp) takes the player's report of position,
  orientation and velocities. [`simulation_object_choose_correction`](simulation_object_correction_choice.cpp) rejects a player's
  position if it differs by more than 2 world units on foot or 5 in a vehicle. The client moves its own unit to the host's
  position only beyond 3 units on foot or 8 in a vehicle. For another player's biped, [`simulation_object_move_at_once`](simulation_object_motion.cpp)
  can leave a move of up to one unit for [`simulation_object_update_smoothing`](simulation_objects.cpp) to blend on screen.

### Who decides whether a shot hits?

The host applies damage. A client can see a hit before the host decides.

1. [`weapon_barrel_create_projectiles`](../../weapons/weapons.cpp) checks the barrel's `projectile_mode`.
   In both local modes the shooter can see the projectile right away. In the other modes only the host creates it.
2. For `_weapon_projectile_local` the trigger controls suffice. For the other modes
   [`simulation_event_send_weapon_fire`](simulation_event_shots.cpp) can send a fire event.
   With `_weapon_projectile_local_with_event`, the shooter can report a hit on the first move as a point relative to the part hit.
   [`c_weapon_fire_event::apply`](weapon_fire_event.cpp) replays the shot on the receiver. It can locate the point in the
   target's current pose so [`player_adjust_shot_direction`](../../players/aim_assist.cpp) can aim there.
3. Follow [the collision test](../../weapons/README.md#how-does-a-bullet-hit) to
   [`projectile_resolve_collision`](../../weapons/projectiles.cpp). A client can choose a shield effect but skips impact damage.
   If a copy of a host projectile sticks or detonates, the client waits for the host's impact event.
   [`simulation_object_apply_state`](simulation_object_apply.cpp) takes body and shield values from the host.

### Joining during play

After [the roster and settings](../README.md#joining-and-a-new-host) and [the map check](../README.md#do-both-machines-have-the-same-map),
follow [`simulation_world_authority_update_late_joins`](simulation_world_and_updates.cpp) on the host.

1. [`simulation_view_open_channel`](simulation_remote_machine_view.cpp) calls [`replication_table_attach_channel`](replication_entity_table.cpp)
   to queue each live host entity for creation and mark the fields the new client needs.
2. After the handshake, `simulation_world_advance_view_join` waits until the client knows every confirmed player.
   It then enables the entity channel. In [simulation_entity_table.cpp](simulation_entity_table.cpp),
   `write_creation` sends the type, creation data and any initial update. On the client `create` builds the local entity.
   The [score table](game_engine_entity_definitions.cpp) starts at zero. Its rows arrive in separate updates.
3. [`c_simulation_view::join_data_is_delivered`](simulation_remote_machine_view.cpp) waits for acknowledgment of the
   creations each type marks `required_for_join`. Other entities can wait. The host checks the players again and
   marks the view synchronized. [`simulation_world_client_update_joining`](simulation_world_and_updates.cpp) starts the client.

Only the synchronous path sends a compressed saved game and the ticks after it
([`simulation_view_start_sending_state`](simulation_remote_machine_view.cpp)).

## Where to start

- [simulation_world_and_updates.cpp](simulation_world_and_updates.cpp) shows the ticks. [game_loop.cpp](../../main/game_loop.cpp) in
  [main](../../main/README.md) shows where a tick calls them.
- [simulation_types.h](../../../include/network/simulation/simulation_types.h) lists every kind of entity and event.
- For a surface that breaks, start at [`simulation_event_send_surface_damage`](simulation_event_senders.cpp).
  [simulation_damage_events_apply.cpp](simulation_damage_events_apply.cpp) receives the event. The note on
  [shattering](../../../docs/notes/shattering.md) explains how the game plays the effects.
- For sessions and connections see [network](../README.md). Follow [a variant from the lobby](../../game_rules/README.md#from-the-menu-to-the-match).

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
| [simulation_event_queue.cpp](simulation_event_queue.cpp) [.h](../../../include/network/simulation/simulation_event_queue.h) | Queues events, client controls and motion for the host, and player and AI controls for clients |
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
| [simulation_control_packets.cpp](simulation_control_packets.cpp) [.h](../../../include/network/simulation/simulation_control_packets.h) | Packs player controls, rebuilds AI controls and collects and applies player motion |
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
| [multiplayer_player_replication.cpp](multiplayer_player_replication.cpp) | Collects changes for occupied player slots, including a requested death marker even if unchanged |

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
