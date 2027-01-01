# Memory: stages, heaps and pools

The game divides up the console's memory itself. The largest part is one range of about 49 MiB.
A *physical memory stage* is a set of allocations in this range that the game gives back all at once.
Within a stage, a subsystem can have a pool or heap of its own that hands out smaller blocks.

## How it works

1. **One range.** [`program_run`](../main/program_lifecycle.cpp) calls
   [`physical_memory_reserve_game_range`](physical_memory_stages.cpp). `g_physical_memory_stages` tracks the free range for up to
   [five nested stages](../../include/memory/physical_memory_bounds.h).
   [`physical_memory_begin_nested_heap`](../../include/memory/physical_memory_stages.h) starts a stage within the free space of the
   current one. Lowering `heap_depth` ends it and frees everything it took.
   [`physical_memory_malloc_fixed`](../../include/memory/physical_memory_stages.h) takes whole pages from the top.
   [`physical_memory_malloc_low`](../maps/map_tags_and_load_progress.cpp) takes pages for a map's tags, its data records, from the bottom.
2. **Until shutdown.** The game state, all that a checkpoint has to bring back, gets its block at startup in
   [`game_state_allocate_storage`](../saves/game_state_memory.cpp). A small separate block, mainly for sound, gives out record pools
   through [`record_pool_new_in_static_memory`](static_memory_pool.cpp).
3. **For a kind of game.** A *game memory stage* sets a budget for each subsystem.
   [`game_memory_select_stage`](../maps/main_map_resources.cpp) chooses the shared stage for menus, multiplayer and distributed
   campaigns, where the host decides and the other machines predict. For other campaigns it chooses among four stages by whether
   play is solo or cooperative and whether the online service is connected.
   Maps with the same stage keep the same allocations. When the stage changes, [`game_memory_switch_stage`](../maps/main_map_resources.cpp)
   calls the release functions in [`g_game_memory_stage_callback_table`](game_memory_stage_callbacks.cpp) and frees the old heap if there is one.
   It starts a new heap and calls the eight setup functions. For example, [`user_interface_memory_pool_create`](ui_heap_setup.cpp)
   gives the interface 1 MiB in the shared stage, 384 KiB in the online campaign stages and 96 KiB in the offline campaign stages.
4. **For one map.** [`main_map_enter_loading_state`](../maps/main_map_resources.cpp) starts one more physical memory stage
   for the map's tags and caches. A cache keeps recently used data, such as textures, in memory to save reads from disk.
   Unloading the map releases this stage even when the next map uses the same budget.

### Where an object fits

At startup [`objects_system_create`](../objects/object_lifecycle.cpp) reserves two pools in the
[game state](../../docs/notes/saving_and_checkpoints.md#what-a-checkpoint-keeps). One holds up to
[2,048 headers](../../include/objects/object_lifecycle.h). The other has 1 MiB for blocks of different sizes.

    object index  ->  fixed header slot  ->  movable block with position, velocity and other fields

[`object_allocate`](../objects/object_memory_and_update.cpp) needs room in both pools.
When [an object goes away](../objects/README.md#one-projectile-from-creation-to-removal), the pools can reuse its
slot and block. The space still belongs to the game state.

### The allocators

- [`loop_allocate`](loop_allocator.cpp) keeps its blocks in address order. In the pool of the objects,
  [`loop_compact`](loop_allocator.cpp) pushes the blocks together and corrects the pointer to each. The interface and voice chat
  pools reuse gaps with compaction turned off. [`loop_reallocate`](loop_allocator.cpp) can still move a block that has no room to grow.
- [`physical_memory_allocator_reserve`](physical_memory.cpp) serves the caches for textures, geometry, sound and animation. It looks
  for a run of pages and evicts old blocks that nobody uses.
- [`c_page_heap::allocate_pages`](page_heap.cpp) gives whole pages to the network heap, which holds events, entities and parts of
  messages.

## Where to start

- [physical_memory_stages.h](../../include/memory/physical_memory_stages.h) shows how a stage starts and where its memory comes from.
- [main_map_resources.cpp](../maps/main_map_resources.cpp) in [maps](../maps/README.md) shows when a stage begins and ends.
- [physical_memory.h](../../include/memory/physical_memory.h) shows how a cache is set up and how it picks the blocks to evict.
- [loop_allocator.cpp](loop_allocator.cpp) shows how a moved block finds its owner. See also the note on [object storage and
  debris](../../docs/notes/object_memory.md).
- [record_pool.h](../../include/base/record_pool.h) in [base](../base/README.md) has the pools of equal records.
- [game_state_memory.cpp](../saves/game_state_memory.cpp) in [saves](../saves/README.md) shows the block that a save copies.

## The files

### Stages and the memory of subsystems

| File | What it holds |
| --- | --- |
| [physical_memory_stages.cpp](physical_memory_stages.cpp) [.h](../../include/memory/physical_memory_stages.h) | Reserves the game's physical memory and starts the first allocation stage |
| [game_memory_stage_callbacks.cpp](game_memory_stage_callbacks.cpp) [.h](../../include/memory/game_memory_stage_callbacks.h) | Sets the order for releasing and rebuilding subsystems that share a heap |
| [campaign_memory_stages.cpp](campaign_memory_stages.cpp) [.h](../../include/memory/campaign_memory_stages.h) | Recognizes the stages of an online campaign, solo or cooperative |
| [ui_heap_setup.cpp](ui_heap_setup.cpp) [.h](../../include/memory/ui_heap_setup.h) | Sizes, creates and releases the screen and widget pool for each game stage |
| [voice_memory.cpp](voice_memory.cpp) | Selects voice chat, voice mail or neither, sets up the chat pool and starts the voice engine |

### Allocators

| File | What it holds |
| --- | --- |
| [loop_allocator.cpp](loop_allocator.cpp) [.h](../../include/memory/loop_allocator.h) | Allocates and resizes blocks, reuses gaps and packs movable blocks together |
| [physical_memory.cpp](physical_memory.cpp) [.h](../../include/memory/physical_memory.h) | Reserves consecutive cache pages and frees eligible blocks to make room |
| [physical_memory_candidates.cpp](physical_memory_candidates.cpp) [.h](../../include/memory/physical_memory_candidates.h) | Compares two runs of pages for eviction. Caps their ages at 300 ticks and prefers the older run if the ages differ by more than 150 ticks. Otherwise prefers the shorter run |
| [page_heap.cpp](page_heap.cpp) [.h](../../include/memory/page_heap.h) | Hands out runs of 4 KiB pages from the network heap's memory and marks them in a bitmap |
| [static_memory_pool.cpp](static_memory_pool.cpp) [.h](../../include/memory/static_memory_pool.h) | Cuts fixed-size record pools from startup memory and updates the allocation checksum |
| [virtual_memory.cpp](virtual_memory.cpp) [.h](../../include/memory/virtual_memory.h) | Defines two allocators: one takes pages from the system, one is for pools that have their storage |

### Callbacks and overrides for libraries and screens

| File | What it holds |
| --- | --- |
| [xmemalloc_overrides.cpp](xmemalloc_overrides.cpp) [.h](../../include/memory/xmemalloc_overrides.h) | Sends voice allocations to the voice pools and one kind of sound request to a fixed block |
| [loop_allocator_zlib.cpp](loop_allocator_zlib.cpp) [.h](../../include/memory/loop_allocator_zlib.h) | Supplies allocation and release callbacks for compression and decompression |
| [ui_heap_release_block.cpp](ui_heap_release_block.cpp) [.h](../../include/memory/ui_heap_release_block.h) | Frees one interface block without clearing the caller's pointer |

### Records and declarations

| File | What it holds |
| --- | --- |
| [physical_memory_bounds.h](../../include/memory/physical_memory_bounds.h) | Lower and upper bounds of free physical memory for each nested stage |
| [static_memory_pool_state.h](../../include/memory/static_memory_pool_state.h) | Startup pool address, bytes used and checksum of allocation sizes |
