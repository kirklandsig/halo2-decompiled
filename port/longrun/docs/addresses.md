# What holds the addresses

A 32-bit program has 4,096 MB of addresses for the game, the graphics driver and the system's own parts in it. On a
graphics card the driver keeps most of its memory elsewhere; no card has been measured here. Where the processor draws
(the software Vulkan driver), everything the driver makes is in the program:

- **Pipelines,** the ways to draw that materials need, are the largest part: some megabytes each, nearly all of the C
  library's heap. The graphics part keeps 240 of them there and 2,048 on a card. Beyond that, one unused for 20 seconds
  is given back, and one unused for ten minutes goes in any case ([how many](../../graphics/docs/shapes.md)). Half of
  what the heap holds is free, in blocks between ones in use, and cannot be given back. Fewer heaps, or large blocks
  taken outside them, came out no better.
- **Textures.** A texel takes 16 bytes there. Past 384 MB those go that no draw has read for ten seconds.
- **Wine's own reserve,** some 680 MB, which the host's driver cannot use.
- **The rest:** libraries and programs, the game's fixed memory and the port's large pieces, some 300 MB each, and the
  threads' stacks.

The largest free piece falls to a few hundred megabytes in the first minutes and stays there: 13 games on the lobby's 11
maps, and an evening of 48 minutes, both ran to their end. With the port's own drawing, which needs no driver
(`HALO2_PORT_GRAPHICS=software`), an evening stays at about 1.2 GB.

With no hole left that is large enough, the driver still says success and gives an address of all bits set; writing
there ends the program. The window's part sees the free piece get small before that, says so and closes the game where
nothing is lost ([When the addresses run out](../../window/docs/closing.md#when-the-addresses-run-out)).
