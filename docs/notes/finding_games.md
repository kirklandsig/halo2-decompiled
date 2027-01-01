# Finding games

The session browser shares one list of games among its callers. A system link search
gets game descriptions in replies on the local network. An online search gets them
later by asking each host directly. The [port](../../port/README.md) supports system
link but has no online service. After a reply, follow [the request to join](joining_games.md)
and [the map checks in the lobby](../../src/network/README.md#do-both-machines-have-the-same-map).

When the caller count is zero, `session_search_open` takes the capacity, allocator and choice
of online or system link search from its caller. Only a successful open increments the count.
A failed start can leave the allocated list for the next
open, even if that caller supplies a different capacity or allocator.

`session_search_set_running(false)` stops the search and frees the list but keeps the caller
count and search settings. The last close also clears the capacity and allocator pointer.

A new system link search picks a random nonzero identifier and sets the last query time to
zero. `system_link_search_update` queues a broadcast on port 1001 when the network clock
is more than 1500 milliseconds past the last query time. Every active update removes hosts whose
last reply is more than 2000 milliseconds old. Exactly at either threshold it waits.

The reply handler checks the version and search identifier against the active search.
`system_link_search_store_reply` compares the 36 host address bytes at reply offset `0x7c` with entry
offset `0xe0`. A matching host wins over an empty slot. Otherwise the first free slot wins. In a
full list a public game with a nonzero state can replace the last entry whose state
number is higher than its own. For example, a game waiting to start can replace one
in progress. [session_states.h](../../include/network/session_states.h) lists the states
in order.

Each entry occupies `0x784` bytes. The search clears a new or replacement entry before
comparing descriptions. If any of the `0x714` bytes differ, it copies the description to
offset `0x70` and sets both the entry's change flag at `0x6c` and the list's change flag.
An identical reply still refreshes the time at offset 4.

When the online search finishes, `online_search_update` puts each host at the same index
in the result list and the list of hosts to probe for connection quality.

The search reads measurements when a host's probe status changes to 2 (partial) or 5
(answered). Both count as replies, as does 4 (disabled). A partial result can lack usable
measurements. A disabled host keeps any earlier measurements.

If the measurements are valid and include data, the search tries to decode the session
description before releasing the probes, which own the data. Only a successful decode
replaces the description and sets its change flag.

[session_search_lists.cpp](../../src/network/session_search_lists.cpp)
