# Joining a game and choosing a host

Read `message_join_request_encode` alongside `message_join_request_decode`. Fields travel in a
different order from the one in memory.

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

The record holds 16 players. The decoder uses the count as read, without checking it
against 16. After reading the request it rejects a negative count or a stream overflow.
It subtracts one from each player's playlist level and rating, so zero represents `NONE`.

Only matchmaking requests (type 2) carry more fields. Average, maximum and minimum level
take seven bits each. Four 32-bit fields follow. First come `host_downstream_bandwidth`
and `host_upstream_bandwidth`, both in bits per second. Then come `median_round_trip_time`
in milliseconds and `search_time` in seconds.

For type 2 the encoder sends a presence bit for `common_clan_id`, the party's shared
clan ID. It sends the 96-bit ID only if it is nonzero. The decoder clears the field if
the bit is zero. Other join types leave it untouched.

## Host election

A host that leaves, or that looks for a better one, compares the members in pairs with
[`network_session_member_is_better_host`](../../src/network/network_session_host_choice.cpp): first who reaches
more of the others, then who has fewer players, then who has the better mix of upload rate and round
trip. A host that means to stay gives way only to a better one that reaches everybody. If the host is
gone, the machines that are left vote
([`network_session_handle_election`](../../src/network/network_session_host_and_peers.cpp)): first the newer list of
members, then who reaches more machines, then the higher upload rate, then the earlier place in the
list. The winner then looks for a better host in the first way.
[`network_session_estimate_hosting_capacity`](../../src/network/network_session_codecs.cpp) makes nobody the host.
It looks for the best member by rules of its own, and the game takes from it only the bandwidth and the
number of players that this member could carry.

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

[join_and_election_messages.cpp](../../src/network/join_and_election_messages.cpp) · [network_session_records.h](../../include/network/network_session_records.h) · [network_session_host_and_peers.cpp](../../src/network/network_session_host_and_peers.cpp) · [session_message_dispatch.cpp](../../src/network/session_message_dispatch.cpp)
