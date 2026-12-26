# port/compat: the compiler layer

The game's source was written for Microsoft's compiler and one processor, the
console's. This folder is what lets another compiler read it, and another PC or
processor give the console's answers. The game's source does not change for it:
`msvc.h` is put in front of every game file, and the folder's headers stand in the
place of the C library's. Each file says at its top what it is for.
[port/README.md](../README.md) has the rules of the C library and of the compilers.
Behind that come two tables of places in the game's source, for work on its picture
and its pace ([below](#the-consoles-picture-and-its-clock-in-the-games-source)).

| File | What it gives |
| --- | --- |
| `msvc.h` | Microsoft's keywords for GCC, the meaning of `__assume(0)`, the time stamp counter's rate, the memory barrier for ARM, `PORT_ROUNDED`, and the words that the port answers the game's two questions: how far the mouse went (`include/mouse_aim.h`) and how many players a campaign takes (`include/campaign_players.h`) |
| `msvc_runtime.c` | host C calls, compiler helpers and the private headers in `runtime/`, built as one object |
| `runtime/text.h`, `runtime/sort.h` | 16-bit strings, case comparisons and the game's sorting order |
| `runtime/print.h`, `runtime/print_float.h` | narrow and wide printing, including Microsoft's two rounding steps for floats |
| `runtime/control_word.h`, `runtime/reciprocal_blocks.h` | the float unit's control word and the reciprocal instructions in assembly blocks |
| `runtime/checks.h`, `runtime/operators.h` | reports from compiler checks and ownership of C++ allocations |
| `xmmintrin.h`, `mmintrin.h` | the vector type and the calls the game makes on it |
| `float_unit.py`, `float_rules.py` | the step between clang's optimiser and its code writer that rounds a float where the console does ([below](#where-a-float-is-rounded)) |
| `kept_objects.py` | objects of earlier compiles, for those who ask for them |
| `float_order.py` | the part of that step that adds three products in the console's order |
| `float_returns.txt` | the game's functions that hand a float back rounded, for that step |
| `reciprocal.h` | the console's approximate reciprocals from a table |
| `x86_in_c.h` | the game's assembly in plain C++, for a processor that is not an x86 |
| `not_x86/` | for the same: the copies of the game's source with those calls in the place of the blocks, and the vector calls of the port's own C files ([not_x86/README.md](not_x86/README.md)) |
| `symbol_names.h` | how a function of the port's C code has to be called for the game's objects to find it |
| `stdio.h`, `stdlib.h`, `string.h` and the others | the C library the game sees |
| `math.h` | the same for its mathematical functions; on an x86 the sines, the arc tangents and the logarithms are the processor's own instructions, which the console's compiler wrote in their place |

## The processor's time stamp counter

The game reads the processor's counter with the instruction for it (`rdtsc`), in ten
places of its source that reach 58 files, and takes it to run at the console's
733,333,333 a second. A PC's runs at a rate of its own, mostly two to five billion.
With the PC's count these would go wrong:

| Reader | What it does with the count |
| --- | --- |
| the waits for memory from the texture cache (`include/texture_cache_allocation_retry.h`, which 13 files include) | try again for a tenth of a second or a whole one, then give up. On a 3 GHz PC they would give up after a quarter of it |
| the game's timing counter (`src/timing_counters_and_fixups.cpp`) | gives seconds |
| the physics library's clock (`src/havok_processor_clock.cpp`) | measures the counter's rate itself, so it was right with any |
| the physics library's marks (`include/havok_timer_marks.h` and five files with a copy) | write the count beside the name of each phase of a step, while the library's own profiler is attached. Nothing in the game attaches it |

On many PCs the counter also begins again at 0 after a sleep. The game takes a time that has gone
back for none, so a wait that a sleep fell into would last for as long as the PC had been on.

So the port answers with the steady clock, at the console's rate. The `rdtsc` macro in `msvc.h`
puts a call of `port_time_stamp_in_place` (`runtime/clock_threads.c`) behind the instruction, which
leaves that count in EDX:EAX and changes no other register. A reading takes some 0.2 microseconds,
and there are six in the first four minutes of a campaign.

`python3 port/runtime/test.py --family time_stamp_test.cpp` runs the game's own timer,
wait and physics clock against the steady clock, and builds every game file that names
the instruction to see that the call follows each one.

## Where a float is rounded

The console's compiler keeps a float on the processor's old float unit (x87) while it can. It
has a double's precision there and is rounded only when it is stored. clang rounds at each step,
cast and name, as the C++ rules say. In one tick of a level that moves the last digit of some
number, and two ticks later a body lies elsewhere. `float_unit.py` stands before clang in the
command of `port/probe.py` and `port/link.py` and gives an optimised game file the console's
roundings. It runs clang to the optimiser's result, which it rewrites with these values in
double, and then from there to the object. The game's source stays as it is.

| Where the console's compiler | the value |
| --- | --- |
| may not use SSE in a file (its line of flags has no `/arch:SSE`) | every step of float arithmetic is on the float unit, over branches and loops |
| may | only this is: a root, a sine and their like, a function's float that comes back unrounded, a double or an unsigned number made a float; an expression that starts from one; what a root, a sine or a return is made of |
| has a variable that nothing but the float unit reads where it is made (`real m = a * b; ... sin(x) * m ... cos(x) * m`) | it is on the float unit too |
| reads such a value with SSE, in a loop, or behind a call of another function | it is stored, so rounded, where it is made; a step right behind the store that begins with it still has it unrounded |
| comes to a choice between two floats, to a step in one arm of a branch (`if (c) t *= x`), or to the truth of a comparison that is kept or is one part of a condition | that is a branch, though clang folds it: a stretch of code ends there |
| has a variable that the arms of a branch set, in a file with SSE | it is in memory where they meet, each arm rounds what it sets |
| reads a field behind a branch that the function itself has stored ahead of it | the float unit reads it from memory, so the arithmetic with it is the unit's; a variable would be SSE's |
| makes a value of what a call returned, and calls another function before the value is used | it is stored, so rounded, ahead of the second call |
| works on a variable in place in an arm (`if (t > limit) t *= x`), in a file without SSE | it stays on the unit on every way |
| returns a float at several places | each return has its own value on the float unit; a variable that is returned has one place in memory |
| returns a float that it worked out in SSE, or read from memory, from one of the 186 functions in `float_returns.txt` | it comes back in a register of SSE, rounded, and the caller goes on in SSE. The console's linker chose this where it saw all callers; a virtual function, or one called through a pointer, returns on the float unit |
| makes a float a byte or another unsigned number (`(byte)(x * 255.0f)`) | what is cut off is worked out on the float unit; for a signed number it is SSE's |
| has more of them than its stack can hold in this order | of three that take turns the third is stored; over a branch, one that lies above another which has to go first, used up or thrown away |
| has one that is wanted only two branches on, each with an arm that does without it | it is stored |
| takes the root, the sine or the like of one number twice | it is worked out once; so is a sum that a root and another line of the same stretch need. The number counts as a variable |
| adds a number to a field through another pointer (`x += *step`) and reads the field again | the next step still has the sum, the later ones the rounded field; a field that a loop adds up is rounded in each turn, a variable is not |
| divides by a constant, or several numbers by one | a product with the inverse; one division of 1 and products, also under a root. A product that is divided begins with what has to be worked out, then takes the inverse, then parameters and constants. Whole numbers divided by a whole number stand alone, and so does `(b - c) / (a * 2)` beside others by `a * 2` where that has no name of its own |

**The order of adding.** The console's compiler ranks the products of one expression, and in a file
with SSE it does not add `x*x' + y*y' + z*z'` from the left: it adds the last two first and `x*x'` last.
`float_order.py` does the same, ahead of clang's optimiser. A sum stays as the source has it when:

- its last product does not rank highest: `z, y, x` does not change, and `x, z, y` does not. Of two
  members the one further from the start of its structure ranks higher, of two variables the later one;
- it is written `y, x, z` and its first factors are read through one pointer, as a matrix's rows are;
- each product is the square of a number in memory (the length of a vector a function was handed);
- its first product reads the first number behind a pointer that the function changes;
- it is put together over several statements, or has a term that is no product.

**To give a sum an order of its own**, write it in two statements. The rule was read off the code that
the console's compiler makes of the game's source: of 936 sums of three terms or more that could be
compared, 873 are in the console's order; without it 690 of 940 are. For the others the compiler's
ranks depend on more: in small functions of their own it gives some of the same lines another order,
and without its link-time step it adds or multiplies 58 of 4,667 otherwise than in the whole program.
Products of three keep the order of the source, which is the console's in 337 of 350. The console's
compiler also takes common factors out, which the port does not do.

Two things these rules do not tell, and the game's source has a line under `GAME_BUILD` where it was
found to matter: a value that the console's compiler stored although they would keep it
(`PORT_ROUNDED(x)` rounds one), and a number that an assembly block reads from memory.

- **To see what it does** with a file: clang's `-S -emit-llvm -fno-discard-value-names -fno-builtin-fabs`
  output through `python3 port/compat/float_unit.py --list FILE.ll` (`--whole` for a file without SSE).
- **To leave it out**: `port/probe.py --plain-floats`, `port/link.py --flag=-DPORT_PLAIN_FLOATS` for a whole game, or an
  unoptimised build. A build with clang's run-time checks (`port/checks`) goes without it by itself.
- **Cost**: a build of the whole game takes about as long as without it, and the program is no larger.
- **To compile less often**: `HALO2_PORT_KEPT_OBJECTS=FOLDER` keeps the objects of the game's files in a folder that
  several checkouts and tests may share (`kept_objects.py`). A file is compiled again when its command, the compiler or
  the text of anything it reads is another one. Unset, nothing is kept. `kept_objects.py --trim GB` limits the room.
- A function that returns a float returns the double in it. On an x86 both come back in one register,
  so the port's C files call and are called as before. On ARM they do not
  ([not_x86/README.md](not_x86/README.md)).

## Another processor: ARM

The game compiles and links for 32-bit ARM Linux with its source as it was written.
[not_x86/README.md](not_x86/README.md) has the build, the first runs in an emulator, what
they need and what comes next. Here is what makes it possible.

| `port/probe.py --compiler clang --target` | What it is for |
| --- | --- |
| `arm` | 32-bit ARM with Microsoft's layout (`thumbv7-pc-windows-msvc`). Every size check of the game holds there. With `--objects` it makes objects for Linux on ARM, in two steps: clang's intermediate form for this target, then code for `armv7a-linux-gnueabihf`, since clang has no Microsoft layout in ELF objects for ARM |
| `arm-linux` | the host's own layout on ARM. The same files fail as on `linux` |
| `arm64-32` | 64-bit ARM code whose pointers have 4 bytes, for phones that run no 32-bit program. The first step is `arm`'s; the second, which `--objects` adds, is `not_x86/arm64.py`'s. How such code and ordinary 64-bit C call each other is in [not_x86/README.md](not_x86/README.md). On a Mac `HALO2_PORT_ARM64_BIAS` names a compiler pass that adds a base wherever memory is reached ([../macos](../macos/README.md)); unset, nothing is added |
| `arm64` | for counting only: with pointers of 8 bytes the game's structures no longer have the sizes that its map files and its own code need |

**The game's assembly.** Its source has x86 instructions at 131 places in 86 files. `x86_in_c.h` has a C body for each kind of block, and `not_x86/source.py` puts
the call of the body in the block's place, which it knows by its instructions and not by any name, in a copy that the compiler reads instead of
the source's file (clang's `-ivfsoverlay`); the probe does this by itself for its ARM
targets. The repository's source does not change. A block that the program has no call
for stops the build with the file and the line, so a new one is never missed.
`--as-written` leaves the copies out and shows what the source alone does: 1,484 of the
1,872 files compile, the others stop at a block.

The bodies round as the console does, and an answer out of range is the PC's
(0x80000000), not ARM's nearest number. `x86_in_c_test.py` runs each block beside the
very call that stands for it, and with `--arm` the calls on ARM too. `-DPORT_X86_IN_C`
with the same copies makes a PC build with the C bodies, to compare a whole game.

**The vector calls.** `xmmintrin.h` has the game's written out for ARM, and
`not_x86/emmintrin.h` those of the port's own C files: put that folder first on the
include path of a build for another processor, and on no other's.

**Casts of floats to integers.** A number out of the integer's range has no answer in
C++. A PC and the console wrap around (-1 as an unsigned number is 0xffffffff) or give
0x80000000; ARM gives the nearest integer that fits (0). Between the two steps
`probe.py` (`pc_casts`) puts the PC's answer in the place of each such cast in clang's
intermediate form.

**Shifts by 32 and more**, or by a negative number, have none either. An x86 takes the
count's lowest five bits; 32-bit ARM takes eight, and 64-bit ARM's vector unit shifts the
other way for a negative count. `pc_shifts` has every count cut to five bits in the same
place. The game's tests of flags do meet such counts when a record holds nonsense.

**The names.** The game's objects call `_Name@N` on an x86 and `Name` on ARM, and a
C++ name has an `A` there in the place of the letter for its calling convention. The
port's functions take both spellings from `symbol_names.h`, so an ARM link finds every
one that the game asks for.

**The rules of the build** that keep the rest as it is on a PC, for the game's files.
The port's own C files take the second, the third and the last:

| Flag | Without it |
| --- | --- |
| `-fmax-type-align=1` | the program stops where a float is read at an address that is no multiple of 4. The state of every animated object is kept at such addresses, and nearly 500 lines of the game's source read or write it. ARM's loads of one word take any address; its loads of floats and of several words do not |
| `-ffp-contract=off` | a product and a sum are joined into one rounding |
| `-mfpu=vfpv3`, in the second step | very small numbers become zero, and a vector that does not lie on 16 bytes stops the program: the vector unit of 32-bit ARM is made so. The first step marks each function with a processor that has the unit, and `probe.py` takes the marks out |
| `-fno-pic` and `-mno-global-merge`, in the second step | a variable that the link joins into another file's record exists twice: the file that defines it goes on writing its own copy, by a local name or as a part of one block, and the others read the record. The screen's rectangle is such a variable: the menus draw nothing |
| `-mllvm -enable-load-in-loop-pre=false`, in the second step | in an optimised game a loop that waits for another thread's plain flag reads it once and never ends. A PC's build has the flag from `port/link.py`; for ARM the optimiser runs in this step |
| `-fms-volatile` | another thread sees two volatile writes in the wrong order |
| `-D__ELF__=1`, in the first step | the headers take the game for a Windows program: its random numbers and its 16-bit text then go to the host's C library, whose characters have 32 bits |
| `-fsigned-char`, for the port's own C files | a `char` below zero is a large number |

**Reads at odd addresses in the port's own files: none is known.** The alignment
checker (`port/checks/run.py --undefined=alignment`) reported none in 3,000 frames of
the first level's opening on Vulkan, a split-screen game and the main menu with the
software picture. What it reports lies in the game's files, and the first flag above is
the answer to that. The vector loads of the port that ask for an aligned address ask
for it on an x86 too.

**Memory that threads share.** An x86 shows other processors one thread's writes in
their order. ARM does so only where a lock, an atomic access or (with `-fms-volatile`)
a volatile one stands between. The game's tasks announce their end through a volatile
flag, and the port's own threads use locks and atomics. A run with every access of every
thread written down leaves these:

| Place | What can go wrong on ARM | The answer |
| --- | --- | --- |
| the file thread's completion flags for a map, geometry, animations and textures, and a music decoder's `m_packet_status` | the flag is seen before the size or the bytes it announces | `not_x86/source.py` makes the member volatile in its copies (its list `VOLATILE`) |

Settings that each thread reads for itself and counts that only a report prints need
nothing. The threads of the window and of a real sound output have not been watched for
this: they do not run without a display and a sound card.

## The console's picture and its clock in the game's source

Two tables for work on the port's picture and pace: **where the game counts on a picture of 640 by 480 dots**, and
**what of the game moves by its update, by the drawn picture or by the clock**. Each names the game's functions, with the
file of `src/` that has them. A `g_` name is a variable.

## 1. The picture's size and shape

### The game's own wide setting

It is bit 0 (value 1) of the console's video flags. In the port `HALO2_PORT_WIDESCREEN=1` turns it on and has the window
show the picture as 16:9 ([window/README.md](../window/README.md#the-wide-picture)); the default is off.
`video_settings_read` reads the flags once at start-up into `g_video_widescreen_enabled`. (Value 8 is the progressive
picture, `g_video_480p_enabled` and `g_video_progressive_enabled`; value 0x10 goes into `g_video_letterbox_enabled`,
which nothing reads; value 0x40 makes the 50 Hz standard 60 Hz.) The game goes on drawing 640 by 480 dots and expects
the television to stretch them to 16:9. **These six places are all it changes:**

| Function | File | With the wide setting |
|---|---|---|
| `render_device_create_basic` | render_device.cpp | tells the display that the 640 by 480 picture is a wide one |
| `render_camera_get_projection_terms` | view_projection_and_weather.cpp | the projection's shape times 4/3: the view's height stays, its sides widen. In a cutscene the tangent is also times 3/4: the sides stay, top and bottom are cut |
| `cutscene_letterbox_get_rectangles` | cutscene_state.cpp | leaves out a cutscene's black bars (an eighth of the height each), but not in the menus' scenario |
| `render_draw_game_views` | render_frame_views.cpp | two players side by side, not one above the other; never in the menus' scenario |
| `new_hud_get_layout_size` | new_hud_state_and_layouts.cpp | the HUD of a small window takes the smallest of its three sizes where it would take the middle one (mode 3) |
| `water_update_transform` | render_queue.cpp | the sheet of water reaches half as far again to the sides, where the level's own sheet is narrower than that (in the port, with either setting, to the view's edges: below) |

What is left out of the drawing follows the projection (`view_compute_projection_matrices`, `planar_camera_from_view`,
`frustum_build_from_camera`), so the wide setting covers it. **HUD, menus, text, screen effects and films are not
covered**: they are placed in dots of the 640 by 480 picture and come out a third wider than they are high.

**The sheet of water is the one place where the port asks for more than the console.** `water_update_transform` widens
a level's sheet by the shape of the view, without the safe area's margins, and the view shows them. Where the level's own
sheet lies between the two, the sea ended short of the view's sides: with the wide setting up to 7 of the 640 dots, and 29 of
the 320 in a quarter window; in the 4:3 picture 25 dots in a window as wide as the screen and half as high (two players,
and the first of three). A television cut that off; a PC's display shows it. So the port takes the projection's own edges
as well (`GAME_BUILD` in the source), whatever the setting. No level's sheet is too narrow for the 4:3 picture of one
player or for a quarter of it, so these are as they were (`console_results/water_sheet.cpp`).

A picture that is itself wide (more dots across, square dots) is another thing: `render_camera_get_projection_terms`
takes the shape from the window already, so with the setting on the view would be 4/3 too wide. It needs the setting's
other effects (bars, split, the cutscene's tangent) without the factors there and in `water_update_transform`.

### How to read the rows

*16:9*: a picture with more dots across, say 854 by 480. *Three times*: 1920 by 1440. *Wider view*: a larger angle in the
same picture. Each column says what goes wrong if the place stays as it is, a dash that nothing does. No row below is
covered by the wide setting unless it says so.

### The picture and the other images drawn into

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `render_device_create_basic` | render_device.cpp | makes the device with a picture of 640 by 480 | nothing gets wider | nothing gets larger | - |
| `frame_buffers_create` | render_device.cpp | headers that read front, back and depth picture as textures: 640 by 480, 2,560 bytes a row, written as numbers | effects read skewed rows | effects read a ninth of the picture, skewed | - |
| `render_target_create`, `render_target_create_permanent`, `render_target_create_temporary`, `render_target_get_size`, `render_targets_update`, `render_targets_initialize` | render_targets.cpp | the 27 images drawn into, by number. 1, 18: 640 by 480. 5, 6, 19, 23, 25 to 27: 320 by 240 (glow, blur, distortion). 7, 8: 160 by 120. They share memory by fixed byte places (307,200, 92,160, 524,288, 65,536) | images of the old shape: glow and blur end short or stretch | the same, and glow and distortion a third as fine as the picture | - |
| the same | render_targets.cpp | images with a size of their own: 9: 512 by 512 (shadow); 10 to 12: 128 by 128; 13: 256 by 256 with 3 levels; 15: 64 by 64; 21, 22: 512 by 256 (water's reflection and what is under it) | - | shadows and water look coarse beside the picture | - |
| `render_target_clear_full_screen`, `render_target_clear`, `surface_select_with_viewport` | render_device.cpp | the part of an image drawn into: whole picture 640 by 480, 128 by 128, or the window times `g_render_viewport_scale` (1/16 to 1) | the right side stays empty | only the top left ninth is drawn | - |
| `texture_stage_set_engine_source` | render_device.cpp | an image's size, 640 by 480 when it has none | as `surface_select_with_viewport` | as `surface_select_with_viewport` | - |
| `saved_screen_fade_draw` | render_device.cpp | copies the picture to image 18 | copy cut off | copy cut off | - |
| `back_buffer_swap` | render_device.cpp | shows the finished picture; can copy it into a bitmap first, no more of it than the bitmap holds | - | - | - |
| `screen_overlay_draw` | render_device.cpp | writes a grey image into the picture; not outside 640 by 480 | not drawn at the right | not drawn past 640, 480 | - |
| `render_view_is_full_screen` | render_filters_and_visibility.cpp | whether one player's window covers the whole picture: exactly 640 by 480. `render_view_draw_scene` asks it before the effects over the whole picture and before the level's own colour filters | answers no: they are left out, as with several players | the same | - |
| `frame_apply_parameters` | render_device.cpp | begins a picture; a timed change of its brightness (`g_fog_gamma_weight`) only with one player in a window of exactly 640 by 480 | the change is not seen | the same | - |
| `render_view_set_constants` | render_device.cpp | the dots' scale for the vertex programs, by the window; 128 by 128 for the small images | - | - | - |
| `render_sky_reflection` | render_sky_reflection.cpp | draws the water's reflection into 512 by 256 with the view's own projection turned over | - | coarse | - |
| `light_shadow_set_constants` | light_shadow_constants.cpp | a shadow's image, 128 to 512 dots by the object's size | - | coarse shadows | - |

### Windows, safe area, split screen

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `render_set_screen_bounds` | shader_pass_parameters.cpp | the screen's and the safe area's rectangle from `g_render_screen_base_width` (640) and `g_render_screen_base_height` (480): **the one place to change the size for most of the game** | HUD and windows stay left | they stay in the top left ninth | - |
| `render_device_initialize` | render_device.cpp | the safe area's margins: 48 at the sides, 36 above and below; progressive 32 and 24 | margins of a television, more than a monitor needs; fewer change the angle of view (`render_camera_get_clip_bounds`) | a third as wide | - |
| `split_screen_choose_grid`, `split_screen_place_view`, `split_screen_get_view_bounds` | view_projection_and_weather.cpp, shader_pass_parameters.cpp | windows on a grid of halves with a gap of 4 dots | - | thin gap | - |
| `render_view_initialize` | loading_text_and_views.cpp | one player's window from grid and layout | - | - | - |
| `render_draw_game_views` | render_frame_views.cpp | how two windows lie (covered by the wide setting) | one above the other: each 3.6 to 1 | - | - |
| `view_camera_from_placement` | view_projection_and_weather.cpp | the angle of a window: times 0.785, 0.5 for one twice as wide as the screen's shape, 0.8 for one half as wide | - (it goes by the grid, not by dots) | - | see "Angle of view" |
| `render_camera_get_clip_bounds` | view_projection_and_weather.cpp | the view's box from window and safe area: **the angle of view counts over the height of the safe area**, and the margins show more. Offsets are parts of 640 and 480 and grow with the picture | - | the view gets a tenth narrower if the margins stay 36 dots; without margins 15 percent | - |
| `split_screen_draw_dividers` | interface_quads.cpp | the lines between the windows: 239 to 241, 319 to 321, up to 640 and 480 | line off the middle, too short | the same | - |
| `ui_get_split_screen_offset` | ui_drawing_and_resources.cpp | moves the pause menu into a quarter or half window: it knows them by a width of 320 or a height of 240 | the shift is not made | the same | - |
| `camera_request_visible_resources` | view_projection_and_weather.cpp | a view of 640 by 480 with margins of 48 that finds what has to be loaded ahead | parts at the sides load late | - | parts at the sides load late |

### Screen effects

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `screen_transition_render` | render_lights_shadows_sky.cpp | the menus' change of screen, 640 by 480 | stops short at the right | in the top left ninth | - |
| `screen_transition_vertex` | fullscreen_passes.cpp | corners of an effect over the screen: 640 and 480 times 0 to 1 | the same | the same | - |
| `screen_transition_draw_rotating_layers`, `screen_transition_draw_bitmap` | fullscreen_passes.cpp | effects around the middle at 320, 240 | off the middle | far off | - |
| `screen_transition_draw_scrolling_strips` | fullscreen_passes.cpp | five moving strips across 0 to 640 at the height 240 | too short | the same | - |
| `exposure_sample_vertex` | fullscreen_passes.cpp | the brightness count's picture of 64 by 48, made from the whole window | - | - | - |
| `screen_quad_draw` | fullscreen_passes.cpp | an effect's rectangle: the window, or 640 by 480 when it draws into image 18 or 20 | cut off in those two | the same | - |
| `screen_grid_draw`, `exposure_sample_draw`, `exposure_curve_build` | fullscreen_passes.cpp | effects over the window's rectangle | - | - | - |
| `screen_transition_distort_begin`, `screen_transition_blur_begin` | fullscreen_passes.cpp | blur by steps of whole dots of the small images | - | a third as wide (if the images grow) | - |
| `crosshair_capture_vertex` | fullscreen_passes.cpp | the scope's picture around the crosshair's place | - | follows the HUD's class (`new_hud_draw_text_widget`) | - |
| `immediate_draw_begin_screen`, `interface_quad_set_material`, `solid_rectangle_begin`, `weather_layer_draw`, `render_project_sphere_to_screen` | render_device.cpp, render_lights_shadows_sky.cpp | from dots to the picture by the window's size (fog, screen images, lens flares) | - | flares and images sized in dots get small | - |
| `disc_error_set_overlay` | disc_error_overlay.cpp | an image centred on 640 by 480 | off the middle | far off | - |

### HUD, text and menus

All their places and sizes are dots, and most of them are in the maps' own data, laid out for 640 by 480. Changing the
code's numbers is not enough: a larger or wider picture needs one scale and one offset between these dots and the picture.

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `new_hud_get_anchor_position` | new_hud_anchors.cpp | the HUD's anchors: corners of the safe area, middle, crosshair, a followed point | right as soon as the safe area is | - | - |
| `new_hud_get_layout_size`, `new_hud_draw_text_widget` | new_hud_state_and_layouts.cpp, new_hud_text_drawing.cpp | which of three HUD sizes (window under 640 or 480 dots) and its offsets from the maps | a half window can count as a whole one | a quarter window (960 by 720) counts as a whole screen | - |
| `hud_marker_draw_list`, `hud_marker_draw_pointer`, `hud_marker_draw_icons`, `player_marker_build` | hud_marker_projection.cpp, hud_marker_pointer.cpp, hud_marker_icons.cpp, player_hud_markers.cpp | names and arrows over players: size and distance from the edge in dots, the letters by the number of windows | - | a third as large | nearer the edge, else right |
| `player_name_draw_label` | game_engine_shared_rules.cpp | messages, 300 dots to each side; the font by the number of windows | - | narrow and small | - |
| `text_draw_characters`, `text_draw_string` | render_device.cpp | text: letters dot by dot | - | a third as large | - |
| `ui_draw_rectangle_outline`, `ui_project_point` | ui_drawing_and_resources.cpp | a menu's parts in depth, around the middle of the given rectangle | right with the right rectangle | parts a third as far apart | - |
| `small_render_targets_create`, `motion_sensor_render`, `motion_sensor_begin_blips`, `motion_sensor_finish_and_composite` | render_device.cpp, radar_blips.cpp, radar_blip_rendering.cpp | the motion sensor's image, 64 by 64 | - | coarse | - |

### Angle of view

The maps and `g_camera_default_fov` give the angle across a 4:3 picture. `camera_view_update_projection` turns it into the height's angle with 4:3 as a number, and
the projection (`render_camera_get_projection_terms`) goes by the height, so a wider picture shows more at the sides by itself. **Leave that 4:3 as it is**:
with the picture's own shape there, the view would lose height in place of gaining width.

| Function | File | What it does | Wider view |
|---|---|---|---|
| `player_control_zoomed_view_angle` | player_control_view.cpp | the player's angle: the unit's from the maps, else `g_camera_default_fov`; divided by the scope's magnification. **The place for a setting of the player's angle** (before the magnification, so that the scope keeps its own) | - |
| `camera_observer_build_view` | camera_observer_motion.cpp | holds a camera's angle between `g_camera_minimum_fov` and `g_camera_maximum_fov`; 4:3 as a number | the limit cuts the angle |
| `camera_view_build_from_axes`, `camera_view_update_projection` | camera_observer_motion.cpp | the width's angle into the height's, with 4:3 as a number; the angle over `g_camera_default_fov`, by which distances count (`g_render_view_storage.camera.scale`) | - |
| `camera_build_first_person_command`, `camera_apply_player_look`, `camera_follow_update`, `camera_free_on_update`, `camera_orbit_on_update`, `camera_spectator_initialize`, `camera_spectator_on_update`, `camera_scripting_on_director_update` | unit_cameras.cpp, camera_free_and_orbit.cpp, camera_director_and_spectator.cpp, cutscene_camera_motion.cpp | the angles of the other cameras (free, following, dead, cutscene) | leave the cutscene's as it is: the scenes are made for it |
| `view_camera_from_placement` | view_projection_and_weather.cpp | the angle where there is no camera, `g_view_default_horizontal_fov` with 3/4 as a number; the windows' factors | - |
| `layered_fog_update`, `weather_fog_layers_update` | view_projection_and_weather.cpp, render_lights_shadows_sky.cpp | layers of weather and fog sized by the angle's tangent | - (they follow) |
| `water_update_transform` | render_queue.cpp | the sheet of water; half the angle counts up to 0.78 (44.7 degrees) | - (the port goes by the view's edges as well) |
| `object_render_batch_setup`, `object_choose_detail_level` | object_render_setup.cpp, render_lights_shadows_sky.cpp | which model by distance times `g_render_view_storage.camera.scale`, the angle's scale | a wider angle takes coarser models nearer, as it should |

The hand and weapon in the player's view go through the same projection, so a wider angle makes them smaller and shows
where the arms end. They need an angle of their own.

### What is drawn, and how fine

| Function | File | What it does | 16:9 | Three times | Wider view |
|---|---|---|---|---|---|
| `visibility_submit_object`, `visibility_submit_instances` | visible_object_submit.cpp, visibility_query.cpp | an object's size in dots, by half the window's height (`g_render_view_storage.projection.scale.y`). Small scenery comes in between 25 and 32 dots | - | scenery stays to three times the distance: right for the picture, more to draw | scenery goes sooner |
| `object_get_distance_fades` | render_lights_shadows_sky.cpp | fades objects by distance times the angle's scale | - | they go where they did, and it shows more | they go sooner |
| `material_choose_detail_pass`, `render_queue_add_surface` | render_queue.cpp | the shader's detail by size in dots (`g_material_detail_scales`). Some callers give 640 for "large": `object_widgets_submit_for_draw`, `assault_queue_site_ring`, `hill_queue_ring`, `material_pass_select`, `shader_pass_set` | - | finer shaders farther away: more to draw | - |
| `visible_geometry_add` | visible_geometry_add.cpp | keeps the size in dots, a quarter of it, in one byte | - | everything over 1,020 dots counts as equal | - |
| `object_render_state_update_lighting` | object_lighting_update.cpp | how often an object's light is made new, by its dots (400, 200, 100, 50, 10) | - | more often: more work | - |
| `weather_particles_render` | view_projection_and_weather.cpp | rain and snow; lines so many dots wide | - | lines a third as wide | - |
| `render_set_split_screen_detail` | render_lights_shadows_sky.cpp | detail by the number of players, not by the picture: from two on a wall's size counts 0.3, with four 0.25, where it counts 0.85 for one, and there are no shadows and no glow. The player's setting `HALO2_PORT_SPLIT_SCREEN_DETAIL` takes the 0.85 for all (`console_results/split_screen_detail.cpp`) | - | - | - |
| `light_transfer_light_object` | fullscreen_passes.cpp | lights a vehicle, a machine or a large piece of scenery once a picture, for the level of detail that the first window shows; a window with another level draws it without light, a flat shape. With the same setting it is lit anew for that window (`console_results/light_in_a_second_window.cpp`) | - | - | - |
| `render_project_point_to_screen` | render_light_setup.cpp | from the world to the window's dots | - | - | - |

## 2. What moves by the update, by the drawn picture, by the clock

### How the game keeps time

- **The main loop** (`main_loop_run_frame`, main_loop_frame.cpp) makes one picture a turn. `main_time_advance_frame`
  (main_frame_timing.cpp) gives the time since the last one, counted in the display's refreshes over the display's rate
  (`g_video_refresh_rate`, 60 or 50). In a game it waits for at least two refreshes, which is what holds the game to
  **30 pictures a second**; `main_time_wait_for_vblank` does the waiting. The menus' screens behind the main menu wait
  for one, so they are drawn up to 60 times a second as they are.
- **Updates**: `game_time_compute_frame_ticks` (game_time_and_random.cpp) turns that time into 30 updates a second. It
  keeps what is left over for the next picture, so a picture has none, one or two; more than two are dropped and the
  game runs slower than the clock. `game_loop_tick` (game_loop.cpp) is one update.
- **With 60 pictures** (one refresh in `main_time_advance_frame`) every second picture has no update. Nothing in
  `game_time_compute_frame_ticks` has to change.

Three kinds of thing follow. What takes the picture's time is right at any rate. What belongs to the update keeps its
speed and moves in 30 steps a second, however many pictures are drawn. **What takes one step a picture and asks for no
time goes twice as fast with 60.**

In the tables, *counted* means that the test below has counted the function in the running game; *read* that no map played
with it had the thing, and the row is from the source alone.

### Twice as fast with 60 pictures: these need the time

| Function | File | What steps once a picture | With 60 pictures | Known by |
|---|---|---|---|---|
| `player_control_apply_look_delta` | player_control_view.cpp | the player's view levels itself while walking, by a share of the *update's* length; the up and down limits of a seat move by 0.0123 (0.7 degrees) | levels twice as fast; limits close twice as fast | counted |
| `player_control_build_action` | player_control_action_builder.cpp | counts pictures: how long the zoom button is held (over 15 goes back to the old zoom when let go), and how long the stick is forward before the view levels itself | half as long to hold, half as long to wait | counted |
| `simulation_controller_set_action` | simulation_event_queue.cpp | keeps a player's action for the update; the next picture's replaces it | a button let go before the next update is **lost**, and so is the one action that `player_control_read_gamepad` gives for a single picture (bit 8 of the third word), whenever that picture has no update. Actions must add up until an update has taken them | counted |
| `simulation_world_submit_local_actions` | simulation_world_and_updates.cpp | hands the players' actions on; a guest in a system link or online game sends them | sent twice as often | counted, a guest's part read |
| `fade_list_rank_and_fade`, from `light_gather_visible` and `shadow_gather_casters` | render_lights_shadows_sky.cpp | the lights (3) and shadows (4) that a window draws fade in and out in 14 and 20 pictures (steps of 0.01 and 0.005 that add up) | twice as fast | counted |
| `object_render_state_update_lighting`, `packed_color_approach`, `vector3d_approach_direction_and_length` | object_lighting_update.cpp, render_lights_shadows_sky.cpp | the light on an object: asked for again after 3 to 60 pictures, then blended by a share a picture | light follows twice as fast, and twice the work | counted |
| `cloths_update`, `cloth_move_vertices`, `cloth_get_wind` | flexible_surface.cpp | **cloth**: the time it is given is not used; one step a picture, its wind too | twice as fast | `cloths_update` counted, the rest read |
| `antenna_simulate`, from `antennas_chains_advance_all` | flexible_chain.cpp | chains and antennas take the time, but their stiffness is a share a picture | stiffer | read |
| `level_wind_update`, `level_wind_sample_noise` | vocalization_selection.cpp | the wind of a map's areas: a random step a picture, and gusts placed by a count of pictures | gusts twice as fast (smoke, sparks, chains) | `level_wind_update` counted |
| `weather_particles_update` | view_projection_and_weather.cpp | rain and snow: fall by the time, but the sideways drift takes a random step a picture | drifts more restlessly | read |
| `layered_fog_update_wind` | view_projection_and_weather.cpp | drifting fog: moves by the time, turns by a share a picture | turns twice as fast | counted in the menus |
| `exposure_update`, `exposure_histogram_measure_range` | fullscreen_passes.cpp | the picture's brightness, looked at every 8 pictures and a fifth of each look counts | the eye gets used to light twice as fast | `exposure_update` counted |
| `screen_transition_smooth_progress` | render_lights_shadows_sky.cpp | the menus' change of screen, smoothed by 0.92 a picture | smooths half as long | read |
| `liquid_draw` | liquid_draw.cpp | electric arcs that belong to no object: 1/30 of a second at each drawing | run twice as fast (four times with two windows) | read |
| `hud_draw_player_messages` | hud_message_display.cpp | while the score list is open, messages are kept by adding one update a picture to their time | they get younger, and stay longer afterwards | counted |
| `window_manager_update` | window_manager.cpp | the menus' clock adds the picture's time in *whole* milliseconds | loses 0.67 of each 16.67: menus 4 percent slow (1 percent now) | counted |

### No harm: counts of pictures that only wait or remember

| Function | File | What it counts |
|---|---|---|
| `visibility_slots_begin_frame`, `visibility_slots_read_results`, `visibility_slots_draw`, `water_test_visibility` | render_filters_and_visibility.cpp | how much of a glare or a light is seen, answered two pictures later: fresher with 60 |
| `render_draw_game_views` | render_frame_views.cpp | up to three pictures held back after a jump of the camera, while shapes and textures come in |
| `object_cached_state_acquire`, `geometry_cache_update`, `texture_cache_advance_frame`, `font_cache_update` | object_lighting_cache.cpp, geometry_cache_blocks.cpp, xbox_texture_cache_update.cpp, font_character_loading.cpp | the age of what the caches hold (lights, shapes, textures, letters) |
| `texture_cache_update_scale` | texture_cache_bitmaps.cpp | textures' sharpness when their cache is full, by steps of 0.01 to 0.05: reacts sooner |
| `particle_emitter_update_particles` | particle_simulation.cpp | whether particles were drawn in the last picture |
| `antennas_chains_advance_all` | flexible_chain.cpp | a chain rests when it was not drawn for 5 pictures |

### Right at any rate: these take the picture's time

| What | Function and file |
|---|---|
| **Player's look**: stick, turning speed, aim | `player_control_submit_local_actions` (player_control_action_submission.cpp), `player_control_build_action`, `player_control_read_gamepad` |
| **Camera** | `camera_modes_update` (camera_modes.cpp) and the camera it calls; `camera_observer_update_all` (resource_requests.cpp) blends from one to the next |
| **Effects**: particles, trails, screen effects, fog and weather's strength | `game_loop_frame_update` (game_loop.cpp) hands the time to `effects_advance_frame`, `particle_systems_advance_roots`, `contrails_advance_frame`, `camera_tumbling_axes_update`, `weather_fade_update`, `liquids_update` (arcs), `interpolators_update` |
| **Rumble** | `rumble_advance_gamepad_effects` (gamepad_rumble.cpp) |
| **Menus** | `window_manager_update` and everything that reads `g_window_manager_time_ms`; a held direction repeats by milliseconds |
| **Sound** | `sound_system_update` (sound_playback.cpp) once a picture, by the clock of its own (`sound_system_update_time`); `game_looping_sounds_update` with the time |
| **Films** | `bink_playback_poll_frame_and_skip` (movie_player.cpp) asks the film whether its next picture is due |

### Right in speed, but in 30 steps a second: these need a picture between two updates

| What | Function and file |
|---|---|
| Everything in the world: players, vehicles, shots, doors, physics, scripts | `game_loop_tick` (game_loop.cpp) and what it calls |
| **The arms and weapon** in the player's view | `first_person_user_animate_weapons`, `first_person_weapon_compute_nodes`, `first_person_weapon_play_state` (first_person_users.cpp); drawing only takes the last pose (`first_person_arms_attach_to_weapon`, `first_person_model_build`) |
| **The HUD's** numbers, bars, crosshair and fades | `new_hud_update_local_player`, `new_hud_fade_update`, `new_hud_update_warning_sounds`, `new_hud_warning_icons_update` (new_hud_state_and_layouts.cpp); `cutscene_update` (cutscene_state.cpp, titles) |
| The motion sensor | `motion_sensor_sample_players` (radar_blips.cpp) |
| Effects' events (what starts when) | `effect_advance_events` (effect_instances.cpp) |
| What is drawn by the time of the last update: the HUD's blinking, marks on walls, a cutscene's camera and names | `new_hud_widget_get_inputs` (new_hud_state_and_layouts.cpp), `decal_update_lifetime` (decal_records.cpp), `camera_scripting_animation_matrix_get` (cutscene_camera_motion.cpp), `player_name_get_opacity` (game_engine_shared_rules.cpp) |

The camera turns with every picture but takes its place from the player's body, which moves with the update: without places
between two updates, 60 pictures show a smooth turn and a walk in 30 steps.

## The tests

| Command | What it tests |
|---|---|
| `python3 port/compat/update_rate_test.py` | the second table. Without game data: that it finds a function of each kind in a small program of its own, and that each function the two tables name is in the game's source |
| `python3 port/compat/start_order_test.py --tag TAG` | whether the order of the game's start-up code matters in a linked program |
| `python3 port/compat/console_results_test.py` | the game's own functions against the console's numbers: 73 places where this compiler, a PC or a slip in the source could give another result. Each is a file of `console_results/` that says what can go wrong; its name runs it alone |
| `python3 port/compat/two_forms_test.py` | the functions with a part of their own under `GAME_BUILD`, in `two_forms/`: with it they give the console's numbers, and each file says whether they would without it |
| `python3 port/compat/evaluation_order_test.py` | every expression of the game's source whose parts C++ leaves unordered, each part followed through the functions it calls: that no part writes what another one reads. It builds nothing and takes about a minute. A place it names needs the console's order written out under `GAME_BUILD`, or a row in its `KNOWN` with the reason why the order does not matter |
| `python3 port/compat/same_code.py COMMIT` | nothing by itself: it builds every game file from COMMIT's source and from this one, with the player's flags, and names each function whose code differs, with the new names carried over; files in which nothing but comments changed, and nothing in the headers they reach, are left out (`--all` takes them too) (`docs/RENAMES.tsv`; one that is not listed there is known by its code). For a clean-up that is to change no behaviour: the console's checker does not see the lines under `GAME_BUILD`. About two minutes; it checks itself first |
| `python3 port/compat/float_unit_test.py` | 159 patterns compiled with and without SSE, 14 of them for the order of adding, checked against console results for 20,000 inputs. Vector calls, unoptimised code and files outside the game must stay unchanged, and each name in `float_returns.txt` has to be a function of the game that returns a float |
| `python3 port/compat/kept_objects_test.py` | that an object of an earlier compile (`kept_objects.py`) comes back exactly when nothing that it was made of has changed: a small file with two headers, compiled again after one change at a time |
| `python3 port/compat/console_code_test.py --tag TAG` | the game's functions that can run alone, each called in the console's program (`build/halo2.exe`, from `tools/check.py`) and in a linked Linux game (`port/link.py --tag TAG --game-opt 2`) with the same 5,000 made-up inputs, and compared bit by bit: some 470 that work with floats, with `--all --inputs 1000` some 1,800 (four and eleven minutes of processor time, six at once). Which words of a record are pointers, counts or bools is found by trying (`console_code/learn.h`, `truths.h`), so data that no level holds comes up too. `console_code/known.txt` says why some differ; `--show FUNCTION` prints the first differences and the input that they come from. `console_code_runner_test.py` tests the comparison itself |
| `python3 port/compat/x86_in_c_test.py` | C replacements for assembly and vector instructions against a million inputs each. `--every` covers every float for single-float inputs. `--arm` adds an emulated ARM run |
| `python3 port/compat/reciprocal_test.py` | reciprocal tables against every 256th input (`all` for every input) and the routines called from assembly. `--windows` runs the Windows routines under Wine |
| `python3 port/compat/campaign_players_test.py` | the game's rules for three and four players in a campaign (`src/campaign_players.cpp`), on a made-up game. Each rule is a file of `campaign_players/`; with their names it runs those alone |
| `python3 port/compat/replaced_names_test.py` | which body survives when the game and the port define the same name |
| `python3 port/compat/msvc_runtime_test.py` | the compiler layer's runtime as a game file reaches it, and 40,000 random numbers printed through it. `--target msvc --wine` as Windows programs, `--target linux` and `--compiler gcc` with the other layouts |
| `python3 port/compat/host_differences_test.py` | nothing: it measures what this PC's C library does otherwise than another's could (`port/README.md`, "Host differences") |
| `python3 port/compat/narrow_parameters.py`, `plain_waits.py`, `type_reports.py` | searches: parameters read in another width than their type's; loops that wait on plain memory; what a game built with the type checks has reported |

**Values that nobody has set.** A variable or a block of memory that was never written often holds 0, and a mistake
stays hidden until it holds something else. A folder's tests can be run with garbage in all of them: clang fills
the variables, the C library of Linux the blocks. The first `#` keeps clang from saying so in every line.

    CCC_OVERRIDE_OPTIONS='#+-ftrivial-auto-var-init=pattern' MALLOC_PERTURB_=165 python3 port/library/test.py

The objects in `build/port/` have the fill in them until the same test is run without it. Of `port/runtime/test.py
--windows --wine` four runs named "trace" fail then: they list each library call of the start, and the fill is one.

The count in the running game needs a program with a call at the start of each function, a script for the gamepad that
reaches a game, the folder of the player's game files and, as every run of the game, `HALO2_PORT_XBE`:

    python3 port/link.py --compiler clang --tag count --port-opt 3 --game-opt 2 --flag=-finstrument-functions
    python3 port/compat/update_rate_test.py --tag count --data FOLDER --script FILE --seconds 600 --list build/count.tsv

It tells the game now and then that the display is two or four times as fast, so that pictures with no update, one and two
all come up, and counts each function's calls in each. `--list` writes every function that was called and its side: how to
look up one that is not in the tables above. It ends with status 1 when a function of the tables is on another side than
they say.
