# What holds the addresses

On a 64-bit PC the 32-bit game shares 4,096 MB of address space with its libraries and the graphics driver.
A large allocation can fail even with plenty free if no single free block is large enough.
[An evening's](evening.md) `room.tsv` gives the largest free block and `holds.tsv` groups the occupied
blocks by kind and size. The figures below are for the software Vulkan driver. No card has been measured here.

- **Pipelines,** the ways to draw that materials need, take several megabytes each. The default targets are
  240 on the processor and 2,048 on a card. The driver can hold more while they are in use.
  See [which pipelines are given back](../../graphics/docs/shapes.md). Free blocks between busy ones can
  keep the C library's heap large.
- **Textures.** A texel normally takes 16 bytes on the processor. Above 384 MB the port can drop textures
  unread for ten seconds. The upper limit for texture images is 768 MB.
- **Wine's own reserve,** some 680 MB, which the host's driver cannot use.
- **The rest:** libraries and programs, the game's fixed memory and the port's large pieces, some 300 MB each, and the
  threads' stacks.

**Games in a row on one map** add some megabytes each after the second one: the driver's code for materials and
effects that no earlier game showed, up to the limit above. The game and the port keep nothing of a finished game.
To see that, or to measure any session without the Vulkan driver, give `evening.py` the option
`--graphics software`: the port then draws by itself, and its memory goes up and down but does not climb.

A software Vulkan driver can report success yet return an address with all bits set. Writing there ends
the program. In a window, `window_room.c` tests whether another 48 MB will fit in one piece and holds
48 MB in reserve by default, and as much again in a software Vulkan driver. See [When the addresses
run out](../../window/docs/closing.md#when-the-addresses-run-out) for when the game saves and when it closes.
