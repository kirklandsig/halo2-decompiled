# Joining a game and choosing a host

Read `message_join_request_encode` alongside `message_join_request_decode`. Fields travel in a
different order from the one in memory.

The header starts with `version`, followed by three 64-bit fields. `session_id` identifies the
destination session, `nonce` identifies the request across retries and cancellation, and
`party_session_id` identifies the joining party. The 288-bit `member_identity` identifies
the joining machine.

The bit `reserves_places` indicates whether a reservation timeout follows. If the bit is
clear, the decoder leaves `reservation_timeout` unchanged. The timeout is in milliseconds.

| Part | Bits in transmission order |
| --- | --- |
| Header | 16 for the ID, three 64-bit nonces, 288 for session data |
| Player count | 5 |
| Each player | 96 for the record, 8 for index plus one, 31 for value plus one |
| Secure address | 1 presence bit, then 32 if present |
| Join type | 2 |

The record holds 16 players. The decoder uses the count as read. Each player sends an XUID,
a level and a rating. The encoder adds one to the level and rating so zero represents `NONE`.

Only matchmaking requests (type 2) carry more fields. Average, maximum and minimum level
take seven bits each. The four 32-bit fields follow in this order: `host_downstream_bandwidth`,
`host_upstream_bandwidth`, `median_round_trip_time`, `search_time`.

A presence bit precedes the optional 96-bit `common_group_id`. For type 2 the decoder clears
that field if the bit is zero. Other join types leave it untouched.

## Host election

`election_decode` reads the session ID, previous and proposed host addresses, membership
version, host member index and bandwidth estimate. A five-bit count precedes up to 16 peers of
six bytes each. Two 16-bit masks follow. The first marks reachable peers and the second marks
agreement on the proposed host. Bits beyond the peer count invalidate either mask.

## Clock messages

`time_synchronize_encode` starts with the session ID and a one-bit type. A type 0 request
writes the current tick count. A type 1 reply carries the peer send time, the host receive
time and the current session time. The comparison callback `time_synchronize_clear` sets all
four timestamps to `NONE` and returns true.

[join_and_election_messages.cpp](../../src/join_and_election_messages.cpp)
