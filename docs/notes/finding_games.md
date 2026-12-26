# Finding games

The first caller of `session_search_open` chooses the capacity and allocator. It also chooses
between online and system link. Successful opens share the list. A failed start can leave the
allocated list for the next open. `session_search_set_running(false)` frees the list but
keeps the caller count and allocator. The last close also releases the allocator reference.

A new system link search picks a random identifier. `system_link_search_update` broadcasts on
port 1001 after more than 1500 milliseconds and removes hosts silent for more than 2000
milliseconds. Exactly at either threshold it waits.

`system_link_search_store_reply` compares the 36 address bytes at reply offset `0x7c` with entry
offset `0xe0`. A matching host wins over an empty slot. Otherwise the first free slot wins. In a
full list a public game with nonzero state can replace the last entry with a higher state.

Each entry occupies `0x784` bytes. A change in the `0x714` bytes copied to `0x70` sets the
change flag at `0x6c`. An identical reply still refreshes the time at offset 4.

Online searches pair each result with a probe at the same index. Probe status 2 gives partial
results and 5 a complete reply. The description must be decoded before releasing the probes
because they own the reply data.

[session_search_lists.cpp](../../src/session_search_lists.cpp)
