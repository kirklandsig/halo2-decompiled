# Joining a game and choosing a host

For the state of a running match, see [joining during play](../../src/network/simulation/README.md#joining-during-play).
Read [`message_join_request_encode` and `message_join_request_decode`](../../src/network/join_and_election_messages.cpp) together.
Fields travel in a different order from the one in memory.

The header starts with `version`, followed by three 64-bit fields. `session_id` identifies the
destination session and `party_session_id` identifies the joining party. The joining
machine generates a `nonce` once per attempt and repeats it on retries and cancellation.
The host checks `member_identity` for an existing member. On cancellation it looks up
the sender by address and ignores the nonce.

The bit `reserves_places` indicates whether a reservation timeout follows. If the bit is
clear, the decoder leaves `reservation_timeout` unchanged. The timeout is in milliseconds.
`NONE` (-1) reserves places without an expiry.

| Part | Bits in transmission order |
| --- | --- |
| Header | 16 for version, 64 each for session ID, nonce and party ID, 288 for machine identity |
| Player count | 5 |
| Each player | 96 for user ID (XUID), 8 for level plus one, 31 for rating plus one |
| Reservation | 1 presence bit, then 32 for the timeout if present |
| Join type | 2 |

The record holds 16 players. The console decoder uses the count as read. With `GAME_BUILD`
enabled, the decoder rejects counts above 16 before reading the players. Both versions
reject a negative count or a stream overflow after reading the request.
It subtracts one from each player's playlist level and rating, so zero represents `NONE`.

Only matchmaking requests (type 2) carry more fields. Average, maximum and minimum level
take seven bits each. Four 32-bit fields follow. First come `host_downstream_bandwidth`
and `host_upstream_bandwidth`, both in bits per second. Then come `median_round_trip_time`
in milliseconds and `search_time` in seconds.

For type 2 the encoder sends a presence bit for `common_clan_id`, the party's shared
clan ID. It sends the 96-bit ID only if it is nonzero. The decoder clears the field if
the bit is zero. Other join types leave it untouched.

## Host election

In [network_session_host_and_peers.cpp](../../src/network/network_session_host_and_peers.cpp),
`c_network_game_session::leave(true)` disbands a hosted session. With `false` the host tries a handoff first.
If it finds no successor, it disbands the session.

`network_session_update_host_handoff` considers only machines the host has sent the latest member list
and settings. [`network_session_member_is_better_host`](../../src/network/network_session_host_choice.cpp)
compares two machines at a time. It favors the one that reaches more machines, then
the one with fewer local players. If both counts tie, a score combines upload rate
and round-trip time. The challenger must lead by more than 0.3 points. A host that
plans to stay gives way only to a better host that reaches everybody.

If the connection breaks, `network_session_host_lost` counts the lost host in the roster.
With two machines the remaining peer can elect itself.
`network_session_handle_election` prefers a newer member list if it knows the proposed host.
Ties favor more machines reached, then a higher upload rate, then an earlier place in the list.
A machine needs the agreement of every surviving member to take over.
If `network_session_update_election` runs out of time, the session closes. The winner can look
for a better host after `network_session_update_host_transition` drops departing peers and those
still unready.

**What happens to the round?** [`simulation_watcher_update`](../../src/network/simulation/simulation_session_tracking.cpp)
sees the new host. On that machine [`simulation_world_become_authority`](../../src/network/simulation/simulation_world_and_updates.cpp)
takes over the client's world in place. [`game_engine_on_authority_change`](../../src/game_rules/game_engine_authority_transfer.cpp)
rebuilds missing entities, restores timers and checks for a win. Play can continue, but in a duel
[the match ends when only one player remains](../../src/game_rules/README.md#how-a-match-counts-its-score).

[`network_session_estimate_hosting_capacity`](../../src/network/network_session_codecs.cpp)
uses separate rules to estimate bandwidth and the number of players a machine could
host. It does not change the host.

`election_decode` reads the session ID, the identities of the previous and the proposed host
(288 bits each), membership version, host member index and bandwidth estimate. A five-bit
count precedes up to 16 six-byte machine addresses. The decoder rejects counts above 16.

Two 16-bit masks follow. Each bit refers to a position in the machine list. `reachable_mask`
marks machines the proposed host can reach. `agreement_mask` marks machines that agree on
that host. The decoder rejects a set bit outside the list in either mask or a stream overflow.

## Clock messages

`time_synchronize_encode` starts with the session ID and a one-bit type. A type 0 request
writes the peer's local tick count in milliseconds. A type 1 reply echoes that time,
then gives the host's receive and send times in milliseconds on the session clock.
The peer supplies its own receive time when it decodes the reply.

The comparison callback `time_synchronize_clear` sets all four timestamps in the second
message to `NONE` and returns true.

[network_session_records.h](../../include/network/network_session_records.h) · [session_message_dispatch.cpp](../../src/network/session_message_dispatch.cpp)
