# Connections, sessions and parties

This folder connects the machines of a network game. A session holds up to 16 machines and 16 players. Each machine is one member
and can bring up to four players. The host keeps the roster of machines and players and the settings such as map and rules.
The other machines are its peers. The leader, who chooses what to play, can be the host or a peer.
A party stays together between games. A System Link game runs in the party session.
The separate match session is for matchmaking.

Two folders inside this one go further:

- [online](online/README.md) deals with the online service: sign-in, friends, messages, matchmaking, ratings and results.
- [simulation](simulation/README.md) keeps machines in step. Follow [a jump and a moving object](simulation/README.md#in-a-distributed-game)
  or [a shot from the client](simulation/README.md#who-decides-whether-a-shot-hits).

## How it works

1. **Startup.** [`network_create_subsystems`](network_startup.cpp) connects the parts of the network and sets up three sessions: the
   party, the session that it is moving to and the match. [`transport_update`](transport.cpp) starts and stops the console's network
   libraries as the Ethernet link comes and goes.
2. **Receiving.** After the menus update, [`network_link_receive`](link_endpoints_and_routes.cpp) reads packets if the network is running.
   A separate socket takes requests to join and other packets sent outside a connection. These go to
   [out_of_band_packets.cpp](out_of_band_packets.cpp). For other packets the link looks up the connection by the receiving socket
   and the sender's address. It drops the packet if it finds no route. Otherwise [`link_connection_read_packet`](link_connection.cpp)
   takes the game data and [`voice_receive_packet`](../sound/network_voice.cpp) takes the voice.
3. **Messages.** In [network_streams.cpp](network_streams.cpp) the acknowledgment stream tracks which packets arrived.
   The message stream resends lost fragments and puts messages back together. [`dispatch_connection_message`](session_message_dispatch.cpp)
   sends each message to the code that sets up the connection, runs the session or keeps the game in step.
4. **The state of the party.** After receiving packets, the game calls [`network_update_services`](network_frame.cpp) to update
   the transport, searches, voice and online tasks. After `simulation_update`, [`network_session_manager_update`](party_and_match_sessions.cpp)
   calls [`session_owner_update`](session_state_machine.cpp) to run the current state if the session manager is initialized.
   Follow the states from the lobby to play, the results and back in [session_states.cpp](session_states.cpp).
   The matchmaking state runs in [session_state_matchmaking.cpp](online/session_state_matchmaking.cpp).
   [`network_session_start_game`](network_session_start_game.cpp) copies the map choice, [game rules](../game_rules/README.md#from-the-menu-to-the-match)
   and roster into the options for loading the map.
5. **Sending.** After the ticks, the steps of the game's clock, [`network_send_frame_updates`](network_frame.cpp) calls
   [`network_session_run_state`](network_session_host_and_peers.cpp) for each session.
   [`network_observer_update`](session_channel_observer.cpp) decides how much may go to each machine. The host of a
   [distributed game](simulation/README.md#in-a-distributed-game) collects changes to send to the other machines.
   [`network_link_update_connections`](link_endpoints_and_routes.cpp) lets the connections send. The game then sends the pending
   messages outside connections.

### Do both machines have the same map?

The lobby can tell that a copy failed. Two different files can both pass these checks.

1. For a map update, [`message_parameters_update_encode`](network_messages_parameters.cpp) sends the campaign ID, map ID and scenario path.
   While copying a map, each machine checks the data against its own header in [`cache_copy_advance`](../maps/cache_copy_state_machine.cpp).
2. [`network_session_interface_update_map_status`](network_session_map_status.cpp) reports local progress.
   [`message_peer_properties_encode`](network_messages_membership.cpp) sends the host the load status and percentage.
   Neither message carries a map checksum. The host shares the reports in [`message_membership_update_encode`](network_messages_membership.cpp).
3. [`network_session_interface_get_members_status`](session_local_users.cpp) combines the reports.
   [`session_lobby_get_status`](../menus_and_screens/session_lobby.cpp) distinguishes a failure here from one on another machine.
   Even a late arrival waits for its own map in [`c_session_state_pre_game::update`](session_states.cpp).

### Joining, and a new host

[`network_session_join`](network_session_host_and_peers.cpp) looks up the host's address and asks the observer for a channel to it.
Sessions and the simulation share a channel when they talk to the same machine. Once connected, the joining machine repeats its
request until the first roster and settings arrive or time runs out. When a party moves, its host first asks for
places for all its players in [`session_state_joining_reserve_for_party`](network_session_client.cpp). The other machines follow in
[`session_state_joining_transfer_party`](network_session_client.cpp). For a roster update the host sends only the changes if the peer has
the version the host keeps for comparison. Otherwise it sends the whole roster. For the objects and scores, follow
[a machine joining during play](simulation/README.md#joining-during-play).

If the host leaves or the connection breaks, see [who takes over and how play resumes](../../docs/notes/joining_games.md#host-election).

## Where to start

- [main_loop_frame.cpp](../main/main_loop_frame.cpp) shows when packets arrive, sessions advance and the game runs its ticks.
  [network_frame.cpp](network_frame.cpp) shows how the game updates services and sends packets.
- [session_states.h](../../include/network/session_states.h) names the states of the session manager and the reasons why matchmaking ends.
- [network_session_records.h](../../include/network/network_session_records.h) has the record of a session and all that it holds.
- [network_session_client.cpp](network_session_client.cpp) shows a party on its way into another session. See also [joining a game and
  choosing a host](../../docs/notes/joining_games.md).
- [session_channel_observer.cpp](session_channel_observer.cpp) shows how the game finds the rate that a connection can take, with the
  note on [channel bandwidth](../../docs/notes/bandwidth.md).
- [session_search_lists.cpp](session_search_lists.cpp) shows how the session browser finds games, with the note on
  [finding games](../../docs/notes/finding_games.md).
- [session_lobby.cpp](../menus_and_screens/session_lobby.cpp) in [menus_and_screens](../menus_and_screens/README.md) shows the lobby on screen.

## The files

### Startup, frame and shutdown

| File | What it holds |
| --- | --- |
| [network_frame.cpp](network_frame.cpp) [.h](../../include/network/network_frame.h) | Updates services, runs sessions and sends traffic on a shared network clock |
| [network_startup.cpp](network_startup.cpp) [.h](../../include/network/network_startup.h) | Connects the packet link, message dispatcher and channel observer to three sessions |
| [network_startup_steps.cpp](network_startup_steps.cpp) | Loads the built-in network settings and registers the game results message at startup |
| [network_lifecycle_object.cpp](network_lifecycle_object.cpp) | Creates the shared network and simulation objects and destroys them at exit |
| [network_memory_initialize.cpp](network_memory_initialize.cpp) [.h](../../include/network/network_memory_initialize.h) | Sets up connections, streams, simulation views and the network heap for each memory stage |
| [network_memory_dispose.cpp](network_memory_dispose.cpp) [.h](../../include/network/network_memory_dispose.h) | Disposes connections and the allocator, allocates views and registers simulation types |
| [network_tuning_defaults.cpp](network_tuning_defaults.cpp) | Sets default limits and priorities for sessions, matchmaking, simulation, bandwidth and voice chat |
| [network_shutdown.cpp](network_shutdown.cpp) [.h](../../include/network/network_shutdown.h) | Cancels online work and closes sessions, channels and the packet link |

### Parties, matchmaking and starting play

| File | What it holds |
| --- | --- |
| [party_and_match_sessions.cpp](party_and_match_sessions.cpp) [.h](../../include/network/party_and_match_sessions.h) | Hosts, joins and leaves the party and the match and tells which session the game is in |
| [session_state_machine.cpp](session_state_machine.cpp) [.h](../../include/network/session_state_machine.h) | Processes queued requests, switches states and repeats updates until the state settles |
| [session_states.cpp](session_states.cpp) [.h](../../include/network/session_states.h) | Takes the party from the lobby to a game or a match, the results and back |
| [network_session_client.cpp](network_session_client.cpp) [.h](../../include/network/network_session_client.h) | Queues match requests, reserves party places and builds the starting player roster |
| [session_client_requests.cpp](session_client_requests.cpp) [.h](../../include/network/session_client_requests.h) | Checks joining players against the roster and ranks parties requesting places |
| [session_lobby_hosting.cpp](session_lobby_hosting.cpp) [.h](../../include/network/session_lobby_hosting.h) | Closes both sessions before hosting offline, online or over a local network |
| [session_local_users.cpp](session_local_users.cpp) [.h](../../include/network/session_local_users.h) | Keeps local players on session rosters and applies the party leader's game choices |
| [network_session_start_game.cpp](network_session_start_game.cpp) | Starts a game with the session's map, rules, players and simulation mode |
| [network_session_map_status.cpp](network_session_map_status.cpp) [.h](../../include/network/network_session_map_status.h) | Reports local map loading progress and refreshes player ratings for the active playlist |
| [network_session_manager_state.cpp](network_session_manager_state.cpp) [.h](../../include/network/network_session_manager_state.h) | Reports the current session state or no state before startup |
| [network_session_manager_stage.cpp](network_session_manager_stage.cpp) [.h](../../include/network/network_session_manager_stage.h) | Reports matchmaking progress, match startup or no active step |

### Host, membership and session settings

| File | What it holds |
| --- | --- |
| [network_session_host_and_peers.cpp](network_session_host_and_peers.cpp) [.h](../../include/network/network_session_host_and_peers.h) | Coordinates joins, departures, roster updates, session settings, clock synchronization and host elections |
| [network_session_membership.cpp](network_session_membership.cpp) [.h](../../include/network/network_session_membership.h) | Assigns player slots, expires reservations, builds roster changes and starts host elections |
| [network_session_host_choice.cpp](network_session_host_choice.cpp) [.h](../../include/network/network_session_host_choice.h) | Ranks successors by reachability, local player count, bandwidth and latency |
| [network_session_state_queries.cpp](network_session_state_queries.cpp) [.h](../../include/network/network_session_state_queries.h) | Tells whether this machine hosts or leads a session and whether the session is live |
| [network_session_channel.cpp](network_session_channel.cpp) [.h](../../include/network/network_session_channel.h) | Finds the sending member by channel even before the first roster arrives |
| [network_session_player_add.cpp](network_session_player_add.cpp) [.h](../../include/network/network_session_player_add.h) | Adds a peer's player to the session or replies with a refusal |
| [join_request_sender.h](../../include/network/join_request_sender.h) | Checks that a request to join comes from the machine that it names (PC version only) |
| [network_session_reservation_find.cpp](network_session_reservation_find.cpp) [.h](../../include/network/network_session_reservation_find.h) | Finds the first active session reservation matching a player's user ID |
| [network_session_leader_query.cpp](network_session_leader_query.cpp) [.h](../../include/network/network_session_leader_query.h) | Checks whether this machine leads the party and returns the session roster |
| [network_session_leave_query.cpp](network_session_leave_query.cpp) [.h](../../include/network/network_session_leave_query.h) | Distinguishes pending departures from host transfers where the former host stays |
| [network_session_parameters_get.cpp](network_session_parameters_get.cpp) | Reads the selected map, playlist, voice relay, game ID and end request |
| [network_session_parameters_set.cpp](network_session_parameters_set.cpp) | Lets the host set player limits, starting roster, game identifiers, seed and voice relay |
| [network_session_summary_get.cpp](network_session_summary_get.cpp) | Retrieves the host's roster of expected players for a live session |
| [network_session_codecs.cpp](network_session_codecs.cpp) [.h](../../include/network/network_session_codecs.h) | Packs rules, player settings and matches, checks a match's roster and estimates what a host can carry |

### Finding and listing games

| File | What it holds |
| --- | --- |
| [session_search_lists.cpp](session_search_lists.cpp) [.h](../../include/network/session_search_lists.h) | Broadcasts local game searches and probes hosts returned by online searches |
| [session_search_results.cpp](session_search_results.cpp) [.h](../../include/network/session_search_results.h) | Records discovery times and host addresses, then looks up listed games by slot |
| [network_session_browser_summary.cpp](network_session_browser_summary.cpp) [.h](../../include/network/network_session_browser_summary.h) | Lists open places, sorts players by score and includes the round clock |
| [network_session_description.cpp](network_session_description.cpp) [.h](../../include/network/network_session_description.h) | Packs and checks session browser listings with settings, players, slots and scores |

### Message formats and dispatch

| File | What it holds |
| --- | --- |
| [session_message_dispatch.cpp](session_message_dispatch.cpp) [.h](../../include/network/session_message_dispatch.h) | Routes messages by sender address, session ID or simulation view |
| [message_type_and_size.cpp](message_type_and_size.cpp) [.h](../../include/network/message_type_and_size.h) | Writes message headers and checks incoming types and sizes against registered limits |
| [network_messages_connection.cpp](network_messages_connection.cpp) | Packs and reads pings, local game searches and connection setup and closure messages |
| [join_and_election_messages.cpp](join_and_election_messages.cpp) | Encodes and decodes session joins, departures, host elections and clock synchronization messages |
| [network_messages_membership.cpp](network_messages_membership.cpp) | Packs and reads roster changes, machine reports, player requests and leadership transfers |
| [network_messages_parameters.cpp](network_messages_parameters.cpp) | Packs and reads session settings, join destinations, countdowns and mode confirmations |
| [simulation_message_codecs.cpp](simulation_message_codecs.cpp) [.h](../../include/network/simulation_message_codecs.h) | Packs and reads view setup, tick updates, player actions, joining data and results |
| [session_boot_message.cpp](session_boot_message.cpp) | Finds the session that handles this machine's expulsion |
| [session_disband_message.cpp](session_disband_message.cpp) | Passes a session closure notice and sender address to the matching session |

### Packets, connections and delivery

| File | What it holds |
| --- | --- |
| [link_endpoints_and_routes.cpp](link_endpoints_and_routes.cpp) [.h](../../include/network/link_endpoints_and_routes.h) | Matches sockets and senders to connections, separates voice and counts traffic |
| [packet_link.h](../../include/network/packet_link.h) | The packet link with its four endpoints, its routes to connections and its traffic counts |
| [link_connection.cpp](link_connection.cpp) [.h](../../include/network/link_connection.h) | Establishes connections, exchanges packets, tracks delivery and closes connections that time out |
| [network_streams.cpp](network_streams.cpp) [.h](../../include/network/network_streams.h) | Tracks packet delivery, resends lost fragments and rebuilds messages in order |
| [sequence_window.cpp](sequence_window.cpp) [.h](../../include/network/sequence_window.h) | Retires old sequence numbers from the circular buffer of a network stream |
| [out_of_band_packets.cpp](out_of_band_packets.cpp) [.h](../../include/network/out_of_band_packets.h) | Groups outgoing messages by address and dispatches incoming messages outside established connections |
| [link_entries.cpp](link_entries.cpp) | Removes a connection's route and moves the last route into its place |

### Channels, bandwidth and voice

| File | What it holds |
| --- | --- |
| [session_channel_observer.cpp](session_channel_observer.cpp) [.h](../../include/network/session_channel_observer.h) | Keeps remote machines connected and adjusts sending rates for packet loss and delay |
| [network_observer_packet_pacing.cpp](network_observer_packet_pacing.cpp) | Times outgoing packets and divides available space between voice and game data |
| [network_observer_voice.cpp](network_observer_voice.cpp) [.h](../../include/network/network_observer_voice.h) | Collects voice chat for the party or match member receiving the next packet |
| [network_bandwidth_estimate.cpp](network_bandwidth_estimate.cpp) [.h](../../include/network/network_bandwidth_estimate.h) | Estimates how many players this machine can host from probes and measured upload rates |
| [network_qos.cpp](network_qos.cpp) [.h](../../include/network/network_qos.h) | Probes machines and online services for round-trip times and transfer rates |

### Transport, sockets and addresses

| File | What it holds |
| --- | --- |
| [transport.cpp](transport.cpp) [.h](../../include/network/transport.h) | Starts and stops network services as the Ethernet link changes |
| [network_socket.cpp](network_socket.cpp) [.h](../../include/network/network_socket.h) | Opens sockets, connects peers and sends and receives packets and streams |
| [transport_endpoint_allocate.cpp](transport_endpoint_allocate.cpp) [.h](../../include/network/transport_endpoint_allocate.h) | Reserves a network endpoint and records its protocol before opening a socket |
| [network_address_checks.cpp](network_address_checks.cpp) [.h](../../include/network/network_address_checks.h) | Checks network addresses, compares endpoints and extracts IPv4 addresses for secure connections |
| [xnet_key_registry.cpp](xnet_key_registry.cpp) [.h](../../include/network/xnet_key_registry.h) | Registers session keys and converts console addresses to secure network addresses |
| [transport_random.cpp](transport_random.cpp) [.h](../../include/network/transport_random.h) | Generates random bytes for game and session identifiers even before network startup |
| [transport_state.cpp](transport_state.cpp) [.h](../../include/network/transport_state.h) | Checks whether network transport is initialized and running |
| [transport_title_address_forget.cpp](transport_title_address_forget.cpp) [.h](../../include/network/transport_title_address_forget.h) | Marks the console's network address for a fresh lookup after shutdown or reset |

### Records and declarations

| File | What it holds |
| --- | --- |
| [network_lifecycle.h](../../include/network/network_lifecycle.h) | Records linking packet transport, message delivery, sessions and the simulation world |
| [network_session_records.h](../../include/network/network_session_records.h) | Session records for machines, players, settings, reservations, joining, departures and host elections |
| [network_player_limits.h](../../include/network/network_player_limits.h) | The largest numbers of players and machines in a session and in a campaign on the console |
| [machine_address.h](../../include/network/machine_address.h) | Defines the six-byte Ethernet address that identifies a player's machine |
| [network_channel_owner.h](../../include/network/network_channel_owner.h) | Session callbacks for channel trust, connection retries, changes and closures |
| [network_membership_update.h](../../include/network/network_membership_update.h) | Records for full session rosters and changes to machines, players and leadership |
| [session_parameters_update.h](../../include/network/session_parameters_update.h) | Host settings snapshots and messages carrying lobby, matchmaking and roster changes |
| [network_session_summary.h](../../include/network/network_session_summary.h) | Groups expected players by party and records shared clan IDs, levels and ratings |
| [session_interface_globals.h](../../include/network/session_interface_globals.h) | Local player records, roster requests, connection test results and map loading progress |
| [network_message_types.h](../../include/network/network_message_types.h) | Message types, size limits and calls for registering, packing and reading messages |
| [network_connection_messages.h](../../include/network/network_connection_messages.h) | Message records for pings, local game searches and opening or closing connections |
| [network_session_messages.h](../../include/network/network_session_messages.h) | Messages for joining, changing players and settings, electing hosts and synchronizing clocks |
| [simulation_message_records.h](../../include/network/simulation_message_records.h) | Messages that set up a view, carry a saved game and run a game in lockstep (synchronous) |
| [network_configuration_records.h](../../include/network/network_configuration_records.h) | Settings for connections, matchmaking, simulation updates, bandwidth and voice chat |
| [network_observer_configuration.h](../../include/network/network_observer_configuration.h) | Settings for connection retries, packet timing and bandwidth sharing between voice and gameplay |
| [network_traffic_samples.h](../../include/network/network_traffic_samples.h) | Records and calls for measuring traffic, packet loss and congestion |
| [system_link_globals.h](../../include/network/system_link_globals.h) | Network link records and the active search for local multiplayer sessions |
| [transport_and_bandwidth.h](../../include/network/transport_and_bandwidth.h) | Records for console addresses, connection probes, bandwidth estimates and recent players |
