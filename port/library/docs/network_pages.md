# Network pages

[pages.c](../pages.c) allocates the game's network records. It divides a run of 4 KiB pages, called a
*span*, into equal-sized slots. Releasing a record frees its slot. Compacting returns empty spans to the
game's page heap without moving live records.

The game builds the page heap in the first page of its reserved memory. `s_allocator_holder` owns a
separate `c_network_page_allocator`. After the base constructor returns, the constructor of
`c_network_page_allocator` installs its own virtual table. The game's table has one entry, but callers
use five slots up to slot 13.
[The link](../../link/docs/names.md#a-name-the-port-and-the-game-both-have) keeps the table from `pages.c`
as directed by `port/link/doubled_known.tsv`.

[Construction and table data](../../../src/network/network_memory_initialize.cpp), [calling
interface and holder destruction](../../../include/main/globals.h), [page provider
interface](../../../include/memory/page_heap.h).

The table gives the arguments to the base constructor `c_paged_heap_allocator` in [pages.c](../pages.c),
at 0x32a850 in the console's program. [network_memory_initialize.cpp](../../../src/network/network_memory_initialize.cpp)
explains what the console library uses them for. The last column describes the port's own allocator.
"Accepted as supplied" means that the port ignores the value.
The port has fixed rules for these choices: it searches the size tables and spans directly, reuses freed
slots, returns empty spans on compaction and protects the span list with a lock.

| Position | Value passed by the game | Rule used by the port |
| ---: | --- | --- |
| 1 | Small size table | Borrow the zero-terminated four-word rows. Select the first class large enough for the request. The first word sets slot size and the third gives the preferred span size. |
| 2 | Large size table | Borrow rows of the same shape. Search these for larger requests and when the small table has no fit. A request above the last row gets its own page run. The second and fourth words of either table have no separate effect on this allocation path. |
| 3 | 0x800 | Accepted as supplied. The game shows one value. |
| 4 | 0 | Accepted as supplied. |
| 5 | 0x400 | At this size and above, search only the large table. Below it, try the small table first. |
| 6 | 0x100000 | Accepted as supplied. The backing heap determines available capacity. |
| 7 | Pointer to the four values 1, 4, 16 and 64 | Accepted as supplied. The allocator rounds the slot size up to a multiple of four bytes. |
| 8 | Placement-constructed page heap | Use its virtual page-size, allocation and release calls. The caller owns the heap and reservation. A null provider gives an empty allocator. |
| 9 | 1 | Accepted as supplied. |
| 10 | 0 | Accepted as supplied. |
| 11 | 4 | Accepted as supplied. The source passes four table values at position 7. |
| 12 | 0x400 | Accepted as supplied. |
| 13 | 0 | Accepted as supplied. |

The port uses argument 5, the console library's page list count, as a size in bytes to choose between the tables.
It uses the third word of each row, the console library's chunk size, as the preferred span size.

For a new span the allocator takes the larger of the preferred size and one slot, rounded up to whole pages. If that request fails and a smaller
span would hold one slot, it tries the fewest pages that will do.

The slot numbers below are positions in the virtual table, counting from zero.

| Interface call | Argument and result rules | Caller evidence |
| --- | --- | --- |
| Allocate, slot 5 | Take the requested signed byte count. The two trailing options are both zero in the game. Return a stable address inside the supplied heap, or null when it cannot fit. A zero-byte state takes a releasable minimum slot. A negative count fails. | The shared game helper compacts and retries once on failure, then counts a successful block. Entity state creation also treats a missing state block as failure. [Allocation helper](../../../src/network/simulation/replication_event_channel.cpp), [entity state](../../../src/network/simulation/simulation_entity_table.cpp), [stream fragments](../../../src/network/network_streams.cpp). |
| Query, slot 1 | Match a live block start in this allocator. Return true and, when an output pointer is supplied, write one game word containing the requested size. On a miss return false and write -1 if asked. | Stream, simulation and session paths query before release. Several set their own fallback to -1 on a miss. [Stream cleanup](../../../src/network/network_streams.cpp), [simulation cleanup](../../../src/network/simulation/simulation_event_dispatch_and_controls.cpp), [session search](../../../src/network/online/online_session_search.cpp). |
| Release, slot 0 | The caller passes the original pointer and -1. Reuse its recorded slot. Null, interior, foreign and already released addresses have no live slot to release. Return void. The caller maintains its block count. | [Shared release](../../../include/network/simulation/replication_entity_channel.h), [session client](../../../src/network/network_session_client.cpp), [entity cleanup](../../../src/network/simulation/simulation_entity_table.cpp). |
| Compact, slot 10 | The argument is zero. Return wholly empty spans to the supplied heap, preserving the addresses of all live blocks. Return void. | [Allocation retry](../../../src/network/simulation/replication_event_channel.cpp), [retry for a sent packet record](../../../src/network/simulation/replication_entity_messages.cpp). |
| Dispose, slot 13 | Return every span and free its bookkeeping. Bit zero of the flags requests the game's scalar delete for the allocator object. The holder passes 1. Return void. | [Holder destructor](../../../include/main/globals.h), [network teardown](../../../src/network/network_memory_dispose.cpp). |

The page heap has a separate base class, `c_page_allocator`. Its constructor at 0x329d20 returns the address
where the game is building the heap. The game fills the `c_page_heap` header and installs its own methods.
The base destructor at 0x329e10 returns
void. The derived heap owns its page bitmap in the reservation. Its allocation call receives a page-size-minus-one
alignment mask, a page-rounded byte count and zero. Its release call receives the same start, byte count and zero. The
game's bitmap updates the holder's page counter. The native allocator keeps individual block sizes outside the payload.
[Construction](../../../src/network/network_memory_initialize.cpp), [base
declaration](../../../include/memory/page_heap.h), [page
operations](../../../src/memory/page_heap.cpp).
