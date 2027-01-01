# The words used here

These terms appear in `port/graphics/` and `port/speed/`. Follow [one frame](../README.md#how-a-frame-is-drawn)
to see how they fit together.

| Word | What it means |
| --- | --- |
| frame | one complete picture, including all views and the interface |
| view | a camera and the part of the frame it draws into. Split screen gives each player a separate view |
| pass | in the [game](../../../src/rendering/README.md#the-passes-and-their-order), one stage of a view, such as drawing shadows. A [Vulkan render pass](vulkan.md#passes-commands-and-waits) groups work on the same targets |
| device's thread | the thread that turns the game's drawing calls into draws. Normally the game's main thread, or [a second thread](device.md#a-second-thread-for-the-drawing) for queued calls |
| draw | a list of triangles with one state: a target, a depth buffer, up to four textures, a color program, tests and a blend |
| target | the memory a draw writes its colors into; it may be read as a texture later |
| shape | what a draw's state asks of the graphics card: the set of states that determines its shaders and its pipeline. Two draws of one shape share both ([more](shapes.md)) |
| band | a set of rows: a target's rows are dealt out in blocks of 16, round and round, to at most 64 bands |
| drawing thread | a thread that draws whichever band has work waiting |
| plan | the work each pixel needs, worked out once per draw from the draw's state (`graphics_plan.c`) |
| the software path | the drawing on the processor, into the memory the game sees. The tests call a run with it alone *headless*, and what it draws is drawn *in the memory*. The other path is the Vulkan backend |
| the plain way | the software path one pixel at a time, with every step worked out again at each pixel (`graphics_raster_plain.c`, `graphics_pixel.c`, `graphics_pixel_colors.c`). It is the reference: each faster form has to give the same bytes. One line of the log, the pixel plan's check, calls it the interpreter |
| the words' interpreter | the same for the game's vertex programs: one vertex, one instruction's words at a time (`graphics_program.c`) |
| span, group | four or eight pixels worked on together, sometimes from different rows or triangles ([the forms](../../speed/docs/how_a_frame_is_drawn.md#a-triangle-in-a-band)) |
| texel | one pixel of a texture |
| fours | in a Vulkan texture, [four neighboring texels packed together](vulkan.md#the-texels-of-an-image) for one fetch. Elsewhere, four pixels or vertices at a time |
| level of detail | which size of a texture a pixel reads. Level 0 is the full size, the others are smaller copies |
| rho | the squared change of a texture's coordinates, in texels, from one pixel to the next: across or down, whichever is larger. Without anisotropic filtering, before the stage limits it, the level of detail is half the base-2 logarithm of rho plus the stage's bias |
| swizzled | stored with the bits of the column and row numbers interleaved in the address |
| kept | held ready from an earlier draw, and checked against its source when the source may have changed: a texture's level as rows of 32-bit texels (`graphics_kept.c`). A kept shape or pipeline is one that a file holds from run to run |
| the lighter way | shaders for small graphics chips: the card itself weighs, blends and usually filters, and its rounding may change a pixel ([more](shaders.md#the-lighter-way)) |
| the exact way | shaders that follow the software path's arithmetic ([more](shaders.md)). Pixels can still differ at triangle edges or where [the card does the blending](vulkan.md) |
| NaN | a float that is no number, such as 0 divided by 0. A comparison of size with one is always false, so a clamp keeps it or turns it into one of its bounds, and the clamp's comment says which |
