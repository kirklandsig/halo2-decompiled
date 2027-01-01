# What holds the addresses

On a 64-bit PC the 32-bit game shares 4,096 MB of address space with its libraries and the graphics driver.
A large allocation can fail even with plenty free if no single free block is large enough.
For a run of [`evening.py`](evening.md), look in `room.tsv` for the largest free block. If it shrinks,
look in `holds.tsv` for the kinds and sizes of blocks that grew. The figures below are for the software
Vulkan driver. A graphics card has its own memory; no card has been measured here.

- **Pipelines,** the ways to draw that materials need, take several megabytes each. The default targets are
  240 on the processor and 2,048 on a card. The driver can hold more while they are in use.
  See [which pipelines are given back](../../graphics/docs/shapes.md). Free blocks between busy ones can
  keep the C library's heap large.
- **Textures.** A texel normally takes 16 bytes on the processor. By default, above 384 MB the port can drop old textures under
  [two tests of their last use](../../graphics/docs/vulkan.md#textures). It makes room against a limit of 768 MB using estimated sizes.
- **Wine's own reserve.** Under Wine, some 680 MB of addresses are set aside where the host's driver
  cannot use them. `holds.tsv` groups unnamed inaccessible blocks under `held, not used`.
- **The rest** includes libraries and programs, the game's fixed memory and the port's large
  allocations, some 300 MB each, and the threads' stacks.

**Games in a row on one map.** Add `--only row2` or `--only row4` to [an evening's command](evening.md).
Compare the `lobby` rows in `stops.tsv` after each game. On Vulkan each game after the second adds some
megabytes for materials and effects first seen in that game. The port can keep their pipelines and textures
for later games. Repeat with `--graphics software` to measure the same plan with the port
doing its own drawing and no Vulkan driver: its memory goes up and down but does not climb.

A software Vulkan driver can report success yet return an address with all bits set. Writing there ends
the program. `port_vk_reached` in `graphics/vulkan/memory.h` checks the address as soon as the driver
allocates memory the processor can read. The window also [checks for room and keeps a reserve](../../window/docs/closing.md#when-the-addresses-run-out)
so the game can save or tell the other players before it closes.
