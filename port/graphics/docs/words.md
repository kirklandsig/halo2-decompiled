# The words used here

The words that the comments and pages of `port/graphics/` and `port/speed/` use without a further word.

| Word | What it means |
| --- | --- |
| device's thread | the game's main thread while it is inside the port's graphics device: it turns the game's drawing calls into draws |
| draw | a list of triangles with one state: a target, a depth buffer, up to four textures, a colour program, tests and a blend |
| target | the memory a draw writes its colours into; it may be read as a texture later |
| shape | what a draw's state asks of the graphics card: the set of states that determines its shaders and its pipeline. Two draws of one shape share both ([more](shapes.md)) |
| band | a set of rows: a target's rows are dealt out in blocks of 16, round and round, to at most 64 bands |
| drawing thread | a thread that draws whichever band has work waiting |
| plan | what is worked out once a draw, so that no pixel has to |
| the software path | the drawing on the processor, into the memory the game sees. The tests call a run with it alone *headless*, and what it draws is drawn *in the memory*. The other path is the Vulkan backend |
| the plain way | the software path one pixel at a time, with every step worked out again at each pixel (`graphics_raster_plain.c`, `graphics_pixel.c`, `graphics_pixel_colour.c`). It is the reference: each faster form has to give the same bytes. One line of the log, the pixel plan's check, calls it the interpreter |
| the words' interpreter | the same for the game's vertex programs: one vertex, one instruction's words at a time (`graphics_program.c`) |
| span, group | four or eight pixels worked on together, sometimes from different rows or triangles ([the forms](../../speed/docs/how_a_frame_is_drawn.md#a-triangle-in-a-band)) |
| texel | one pixel of a texture |
| fours | with textures on the card, an *image of fours*: each texel holds its own four bytes and those of the texels after it, below it, and below and after it, so that a filtered read is one fetch (`vulkan/texel_formats.h`). Elsewhere, four pixels or vertices at a time |
| level of detail | which size of a texture a pixel reads. Level 0 is the full size, the others are smaller copies |
| rho | the squared change of a texture's coordinates, in texels, from one pixel to the next: across or down, whichever is larger. The level of detail is half its logarithm to base 2, plus the stage's bias |
| swizzled | stored with the bits of the column and row numbers interleaved in the address |
| kept | held ready from an earlier draw, and compared with its source before it is used again: a texture's level as rows of 32-bit texels (`graphics_kept.c`). A kept shape or pipeline is one that a file holds from run to run |
| the lighter way | shaders for small graphics chips: the card itself weighs, filters and blends, and its rounding may change a pixel ([more](shaders.md#the-lighter-way)) |
| the exact way | shaders that follow the software path's arithmetic, so that both paths give the same picture ([more](shaders.md)) |
| NaN | a float that is no number, such as 0 divided by 0. A comparison of size with one is always false, so a clamp keeps it or turns it into one of its bounds, and the clamp's comment says which |
