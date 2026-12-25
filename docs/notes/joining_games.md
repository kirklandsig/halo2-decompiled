# Joining a game and choosing a host

Read `message_join_request_encode` alongside `message_join_request_decode`. Fields travel in a
different order from the one in memory.

The three nonces identify the destination session, the particular request and the joining party.
The second nonce lets a retry or cancellation identify the same request. For a reservation, the
field called `secure_address` can hold a timeout in milliseconds. When the presence bit reads
zero, the decoder leaves the old address value in place.

| Part | Bits in transmission order |
| --- | --- |
| Header | 16 for the ID, three 64-bit nonces, 288 for session data |
| Player count | 5 |
| Each player | 96 for the record, 8 for index plus one, 31 for value plus one |
| Secure address | 1 presence bit, then 32 if present |
| Join type | 2 |

The record holds 16 players. The decoder uses the count as read.

The added one lets zero stand for `NONE`. Only type 2 continues. Average, maximum and minimum
level take seven bits each. The four 32-bit fields follow in the order `address0`, `address1`,
`address3`, `address2`. A presence bit precedes an optional 96-bit identifier. Absence clears
`xnaddr` for type 2. Other types leave it untouched.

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
