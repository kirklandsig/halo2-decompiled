// @flags /O1 /Oi /Oy- /arch:SSE /Gr
#include "view_context_storage.h"
#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "unknown_13927e.h"
#include "globals.h"
#include <string.h>

struct s_510c4c;
extern s_510c4c *g_510c4c;
extern point3f *g_468720;
extern real g_4e69c0[4];

struct s_4e6950
{
    s_color_bits field_0;
    point3f field_c;
    real value18;
    real value1c;
    real value20;
    real value24;
    byte unknown28[0x70 - 0x28];
    real user_values[4];
};
extern s_4e6950 g_4e6950;

struct s_interface_pulse
{
    char delay;
    char ticks;
    char repeats;
    byte unknown03;
};

struct s_float_rect
{
    real x0;
    real x1;
    real y0;
    real y1;
};

struct s_widget_quad_2b11;
void function_1396c7(long arg_0, point2f *arg_1);
real function_200891(s_interface_pulse const *arg_0, bool arg_1);
real function_2008fc(s_interface_pulse const *arg_0, bool arg_1);
void function_22a664(s_widget_quad_2b11 const *arg_0, s_float_rect const *arg_1,
    long arg_2, long arg_3, long arg_4);

// score 14 (was 14): r131, r232 and r234 unchanged. Draw bounds source ADD/LEA and occupied-width/half-height XMM homes differ.
// r133 unchanged. Draw bounds source ADD/LEA and occupied-width/half-height XMM homes differ.
// Round 74: half-height lower/all/upper/early-lower copies 14/20/14/14;
// half-width right/all/early-right copies 14/14/14; bounds pointer with early-right copy 12
// (one-use pointer, not kept without a match). Opening graph restored.
// Earlier at 70 (from 103): frame 0x50 agrees; pulse/entry setup and second-pass
// the copy source address and occupied-width/height registers still differ.
// Earlier: frame 0x50 agrees; pulse/entry setup and second-pass
// tag/index and row-X scheduling differ; aggregate quad 103;
// half-height first 103; signed mask 103; shared ordinal word 229, byte 229.
// shared resolved result 103; shared tag 103; shared pulse receiver 103;
// all three shared 103; positive first-pass validity block 103.
// Fresh first-pass entry base 70; indexed user 103; user before table 215;
// shared entry/sequence/user combination 103/103/103; extent values 103;
// late accepted mask 229. Pulse-base setup and second-pass homes still differ.
// First-pass coordinate value 250; coordinate library copy 250; first entry value 239; draw entry value
// 164; both entries 243; horizontal real array 203; width sprite value 189; draw sprite value 174. Pulse
// setup, draw carriers and running-X allocation remain.
// Earlier at 70 (from 70): native pulse row, first/draw/both pulse receivers, occupied-width
// Earlier: native pulse row, first/draw/both pulse receivers, occupied-width
// accumulation and half-width/half-height/both product chains all 70. Pulse-base setup,
// draw tag/sequence homes and running-X scheduling remain different.
// pulse-base setup and draw-pass row/sequence homes remain;
// scalar row X/Y/both 89/87/89; native rectangle library copy 70;
// pulse array after user base/base before row offset/named row offset 70/70/70; sequence count once 161.
// Earlier at 70 (from 70): pulse/table entry schedule and draw-pass carriers remain;
// pulse/image/sprite reads at use 224/155/137; pulse guard first 78;
// first sequence count once 209; positive draw arm 70; occupied width first 70; exhaustive bitmap result 148.
// Earlier at 70 (from 70): pulse/table setup and draw-pass register scheduling still differ.
// selected-entry scope 81; live draw sequence 70; live first sequence 70; both sequence bindings 70
// native first entry 70; native draw entry 70; both entry references 70; native dimension inputs 70.
// Earlier at 70 (from 70): pulse/table setup, draw-pass carriers and running-X scheduling remain.
// Earlier: pulse/table entry schedule and draw-pass carriers remain;
// Earlier: pulse/table setup and draw-pass register scheduling still differ.
// Earlier: pulse/table setup, draw-pass carriers and running-X scheduling remain.
// Complete first index 209; absent-index guard 70; both 209; bit after query 70;
// first/draw/both image field bindings 70/70/70; complete first index with both fields 209.
// pulse/table setup, row X and query/width scheduling remain.
// Half-height after center advance 39; chained quad stores 86; center scalar/point 134/190;
// completed bounds 133; bounds with late half-height 62; center and bounds 137; center through draw 134.
// Earlier at 39 (from 39): table/pulse setup, row-X carrier and query/width schedule remain;
// Earlier: table/pulse setup, row-X carrier and query/width schedule remain;
// query before sprite 39; horizontal/vertical/both coordinate spans 39/39/39;
// direct query product right/left 39/39; query with spans 39; spans/direct query 39.
// Round 277: draw-shared quad/rectangle/both and pre-center quad/rectangle/both 39 each;
// signed-word selection mask 169; read-only computed draw scalars 39.
// Earlier at 29 (from 39): pulse/table setup, rectangle source address and occupied/height registers differ.
// Two-use width/query operands 35; height before advance with those operands 29 kept;
// horizontal/vertical output phases 112/111; operands with horizontal phase 109;
// coordinate source base 37 (rejected); native output names 39; operands with names 35.
// Earlier at 29 (from 29): table/pulse setup, rectangle source and occupied/height registers remain;
// rectangle memcpy 29; native zero rectangle 132; both 132; occupied result 70; copy/result 70;
// zero/result 156; all boundaries and native quad 156/156.
// Earlier at 14 (from 29): the prologue now matches (per-player record base with the
// Earlier: pulse/table setup, rectangle source address and occupied/height registers differ.
// Earlier: table/pulse setup, rectangle source and occupied/height registers remain;
// Earlier: the prologue now matches (per-player record base with the
// pulses at +0x2c); the draw pass's bounds source (ADD/LEA) and the advance/half-height
// XMM3/XMM4 roles remain. Bounds record pointer local 12 (once-used, not kept);
// query-first advance 12; half-height first 24; named advance 53; advance as
// product + x 12; quad declared first 12; dimension names 12; half-height declared
// first 12; halving as division 12; a 600 s permuter run, none below 12.
// Frame and query schedule agree; pulse/table acquisition, draw-copy ADD versus
// LEA and occupied-width/height SSE roles remain different; native draw bounds 29; native width
// bounds 29; native bounds records 29; complete native quad 29; quad and draw bounds 29; quad and
// width bounds 29; complete native boundaries 29; vertical corner order 32.
// pulse/table setup, rectangle source and occupied/height homes remain;
// dimension names, entry height/width, height/width at use and vertical/horizontal/early vertical bounds
// 29, 29, 29, 35, 200, 47, 54, 40.
// Native first/draw/both sequence records and full image-group fields 14 each; occupied width
// before half-height 28; combined draw/both/group source types with early occupied width 28 each.
// source fields 144; native quad 14; fields and quad 144; initialized quad 14;
// fields and initialized quad 144; input record fields 152; input record and quad 152;
// input record and initialized quad 152.
// Round 7: real-pointer bounds and memcpy 14 each; staged both/width/height conversions 85/72/88;
// width/height product splits 26/14; final-address pointers with split/const/original dimensions 100 each;
// record-base pointer 12 (not kept); with const dimensions/height split/width split 12/12/24;
// height at each use 18.
// Round 13, all on the bounds-record pointer (12): half-height after the advance 18; corners from
// a bounds rectangle 37; corner 3 before 1 and 2 16; shared corner values copied from the quad 28;
// pulse-first products 12; conversion-first extents 12; y before x in each corner 20; pulse query
// after the extents 53; half-height/half-width written at each use 18/189. The advance product
// takes XMM4 and the half-height copy XMM3 under every statement order (retail XMM3/XMM4).
// Round 41, all on the bounds-record pointer (12): pulse/half-width renamed to sort last 12/12; const
// extents 12; corner stores in a block scope 12; named advance 53; final/both steps as `x = product + x`
// 12/12; final/both products with swapped operands 12/12. Without the final x step (diagnostic only) the
// draw block takes retail's XMM3/XMM4, so the advance product's spill across the calls sets the colouring.
// Round 52: both passes' sequence lookup as one force-inline helper (first bitmap and first sprite's
// bounds) 244 (868 bytes); that helper in the draw pass only 14 (same code); both advance products as
// pulse * half width 14; width/height conversions first in the half extents 14; the default bounds
// set field by field 14. Retail keeps the advance in XMM3 and the half height in XMM4 (ours the reverse)
// after the 0.5 constant in XMM3 and the converted height in XMM4 both die.
// Round 60, on the bounds-record pointer (12): named left/right/top/bottom 37; named top/bottom after the x step 30,
// before it 23; advance named between the half extents 26; named advance 53; scalar center copies 12; a corners
// rectangle 37. Named values flip the running position's XMM6/XMM7 before they reach XMM3/XMM4.
// Round 50 (m3 lane 2, fast): half extents through a force-inline (span, size) helper 85 (846 bytes), through force-inline rectangle width and
// height helpers 85 (846 bytes); the delay's seconds through a force-inline ticks helper 14 (same code); the corners through a force-inline
// (quad, x, y, half width, half height) helper or a (quad, center pointer, ...) helper 14/14 (same code); the two x steps through a force-inline
// (position, half width, pulse) helper 14 (same code); named advance with/without the bounds-record pointer 53/55.
// Round 92 (m3 lane 12, fast): any `__assume` anywhere (float bounds on the pulse, half extents, x, y or a named advance; integer and pointer
// forms) 73 at 848 bytes, with the bounds-record pointer 71: the first loop's base moves and XMM3/XMM4 stay. Named first advance with a raw final
// product, before/after the half height 14/14; half height after the first x step 20, with the bounds-record pointer 18 (the advance takes XMM3, the
// order is lost); named advance before that step 20; a copy of the half height 14; the final product named after the first draw setup 14.
// Round 96 (m3 lane 12, fast, all on the bounds-record pointer, re-measured 12): both x steps as `x = x + product` 12; named advance
// used by both steps 53 (the draw block reschedules and the pulse query moves); the 0.5 factor as a named const 12; the default
// rectangle declared before the bitmap index 12. The advance product still takes XMM4 and the half-height copy XMM3. Without the
// pointer: the converted width/height first in each half extent 14 (same code).
// Round 96 (m3 lane 16, fast control 14): the bitmap entry pointer read at each use 120 (852 bytes); the
// sequence index read at each use 14; the default rectangle set field by field 14; half height computed before
// half width 26; the draw pass's sequence through the existing bitmap-sequence type with the first sprite's
// bounds as `sprites->bounds` / `sprites[0].bounds` 14/14 (the copy source stays ADD). The two XMM3/XMM4
// values are the advance product (then the new x, in place) and the half-height copy (then y + half height).
// Round 64 (m3 lane 2, fast): permuter on this body (600 s, 50 tries) best 14; the corner array declared at the top
// of the draw loop 14; only the first step's product as pulse * half width 14; the draw arm as `if (bitmap_index !=
// NONE) { ... }` in place of `continue` 14; one sprite index variable for both passes 14 (all same code); the
// bounds-record pointer with that positive arm 12 (the pointer's own gain; XMM3/XMM4 unchanged, not kept).
// Round 109 (m3 lane 16, fast control 14): the half extents declared before the draw loop 14; as one 2-D vector local 14;
// the pulse pointer computed at the top of the draw loop 14; the bounds as the existing box2f type 14 (all four the same
// code); a separate draw-loop counter 38. Matched siblings 0x22bbca/0x24f0fc build their quads in a four-corner loop,
// which retail keeps as a loop there; retail's eight straight stores here rule that form out.
// Round 111 (m3 lane 16, fast control 14; all on the bounds-record pointer, re-measured 12): the eight corner stores as all x then
// all y 87, all y then all x 86, corners 0, 3, 1, 2 16, the two top y stores first 87, x stores 0, 3, 1, 2 then the y stores 87,
// the y stores then x stores 0, 3, 1, 2 87 (846 bytes where 86-87); named x and y spans after or before the pulse query 12/12,
// named sprite width and height 83 (846 bytes), full extents named before halving 12, only the height 12, `0.5f * (...)` for the
// half height or both 12/12 (12 = same code); the advance assigned inside the first x step (`x += advance = ...`), declared at the
// step, at the loop top or at function scope, or as `x = (advance = ...) + x`, 53 each (the named-advance code). Re-measured with
// the listing: half height at each use 18 (the advance then takes XMM3 and the half-height copy XMM4 as retail, but the half
// height is computed after the x step, the 0.5 moves to XMM7 and x to XMM4). Diagnostic: the advance kept beside the position in
// one three-real local 53 (same as a named advance). The two free registers at the product are XMM3 and XMM4 in both builds;
// retail gives the product the lower one, ours the higher.
// Round 162 (m3 lane 8, fast with 0x2008fc 0x200891; control 14): each corner copied from the running position and then
// offset (0x24ecae's idiom) 181 (921 bytes); the pulse pointer computed before the bitmap entry pointer 14 (identical).
// A compile-only build without /GL does not reproduce the draw block (the pulse helper's return register differs).
// Round 122 (m3 lane 9, fast with 0x2008fc 0x200891; control 14): 0-7 unused locals at the top 14 at every phase; the draw
// pulse, bitmap entry and sequence entry pointers each as pointers to const 14/14/14; the corner array declared at function
// scope 14 (all same code).
// M3 lane 16 r121 (fast with 0x2008fc 0x200891, control 14): the sprite width and height converted into named reals first 85
// (846 bytes); a block-local center point for the corners with the running x stored once after the draw call 85 (852 bytes);
// the bounds copy as memcpy 14 (same code: ADD stays); the second step's product commuted 14 (same code); the running
// position declared first in the function 14 (same code). Re-measure: named advance 55 (the pulse call then sinks below the
// half extents).
// Round 166 (m3 lane 7, fast with 0x2008fc 0x200891, control 14): the first pass's width scale defaulted in an else arm
// 214 (856 bytes); the corner array as a four-point aggregate initializer 14 (same code); the second x step moved up to just
// after the corners 98 (843 bytes, the product spill goes); one pulse pointer at the draw loop's top ahead of the entry
// pointer and mask test 14 (same code); the first pass's bitmap tag index named once for its test and lookup 14 (same code).
// Round 111 (m3 lane 10, fast with 0x2008fc 0x200891, control 14; on the bounds-record pointer, re-measured 12, where only the
// advance/half-height XMM3/XMM4 pair differs): one pulse-array pointer at the top for both loops 27 (the prologue moves); the running
// position as two scalar reals 36 (frame 0x54); the vertical +50 step before the horizontal centring 19; the lower corners' y as
// `half height + y` 12, with the right corners' x as `half width + x` too 12 (same code). Re-measured: half height after the first
// x step 18 (x moves to XMM4 and 0.5 to XMM7).
// Round 189 (m3 lane 5, fast with 0x2008fc 0x200891; control 14): the repeated corner values read back from the corner
// just stored (`[1].y = [0].y`, `[3].y = [2].y`) 30, the x pair the same way 32, all four 30 (the x/y spans swap XMM1/XMM2);
// the first sprite record through a two-use force-inline accessor in both passes 12 (retail's `lea esi, [eax + 8]` copy
// source, as the bounds-record pointer; only the XMM3/XMM4 pair left; not kept, 2 lower without a match); that accessor
// with the y read-backs 28. All restored.
// Round 93 (m3 lane 2, fast; on that two-use first-sprite accessor, re-measured 12 with only the XMM3/XMM4 pair left):
// the half factor applied to each span before the sprite size 12 and the sprite size first in each half extent 12
// (both reassociated to the same code); the four edges named after the x step (left, top, right, bottom) 12 (same
// code); the lower and right edges named first 91 (852 bytes). All restored to the body without the accessor.
// Round 106 (m3 lane 14, fast with 0x2008fc 0x200891, control 14): the corners stored through a trivial force-inline
// point setter 14; the first x step through a reference bound to the running x 14; the half height and the corners in
// their own block scope 14; the last corner's y read back from the corner before it 14 (forwarded); descriptive names
// for the pulse and the half extents 14 (all five the same code: the advance product keeps XMM4, the half-height copy
// XMM3, so the pick is not a name tie).
// Round 210 (m3 lane 4, fast with the bounds record through a one-use pointer, re-measured 12 with only the XMM3/XMM4
// pair left): the half height computed before the half width 24 (its copy goes straight to XMM3, the advance keeps XMM4);
// the first x step as `x = advance + x` 12 and both steps' products commuted 12 (same code); every corner's y stored
// before the x values 86 (846 bytes); the corners stored in [0], [3], [1], [2] order 16. All restored to the body
// without the pointer.
// Round 212 (m3 lane 4, fast with 0x2008fc 0x200891; control 14): the first sprite record through a two-use forceinline
// accessor in both passes re-measured 12 (round 189's form; an accessor returning the bounds rectangle itself keeps the ADD,
// 14); on the record accessor, every form the same code at 12 (the advance product still XMM4, the half-height copy XMM3):
// the corners through a `point2f const &` to the running position; the half height through a `real const &` in the corners;
// the pulse bound by `real const &` to the call's result; both half extents bound by `real const &` to their temporaries;
// only the half width so bound. All restored to the body without the accessor.
// M3 lane 3 r260 (fast with 0x2008fc 0x200891, control 14): both half extents in one declaration 14; the centring steps as
// plain assignments 14; the first pass's width sum as `sum = product + sum` 14; the corner array declared ahead of the first
// x step 14; the first pass's pulse query written in the sum (no pulse local) 14 (all the same code).
// m3 lane 14 r111 (one-file LTCG screen of this file with its callees' objects; it reproduces the XMM3/XMM4 pair, the
// running x takes XMM5 there where the full build has XMM7): 0 to 32 dead initialised locals at the top never move the
// advance product off XMM4 (not a symbol-count tie); the pulse as `real const`, both half extents as `real const`, the
// corners as a flat array of eight reals, all the same code; the bitmap entry pointer computed after the pulse query
// 14 -> worse (the entry load moves past the call); the four corner edges as const locals named after the x step worse.
// M3 lane 4 r216 (fast with 0x2008fc 0x200891, control 14): the stepped x named where it is computed (`real center_x =
// x + half width * pulse;`, stored back and used by the corners) 89 (852 bytes), with the y in a `center_y` too 89; the
// corners through a `point2f const &` bound to the running position after the step 14 (same code); the second x step
// moved ahead of the draw call 97 (843 bytes); the corners in [2], [3], [0], [1] order 90 (852 bytes).
// M3 lane 3 r266 (fast with 0x2008fc 0x200891, control 14): the half height bound to a `real const &` (alone) 14; the half
// width so bound (alone) 14 (both the same code); the step and the corners in a forceinline (corners, center, half width,
// half height, pulse) helper given the half height as an expression (a parameter-only value) 14 (same code: the advance
// keeps XMM4); a named advance with the half height written at each use 24; the bounds-record pointer with the half
// height at each use 18 (the copy source becomes retail's `lea esi, [eax + 8]` and the advance takes XMM3, but the half
// height is formed after the step, x moves to XMM4 and 0.5 to XMM7).
// M3 lane 4 r221 (fast with 0x2008fc 0x200891, control 14): the advance bound by `real const &` to its product and
// used by both x steps 55 (first difference +0x129), by the first step only (the second written out) 51 (850 bytes);
// the half height built in place (`= y1 - y0; *= height; *= 0.5f;`) 14, the half width so 14, both 14 (all three the
// same code: the advance product keeps XMM4 and the half-height copy XMM3).
// M3 lane 2 r112 (fast with 0x2008fc 0x200891, control 14): the half height declared ahead of the half width and assigned
// after it 14 (same code); the half width computed ahead of the pulse query 28; named top and bottom edges (`y - half
// height`, `y + half height`) for the corners 32 (first difference +0x119); the running y or x held in a scalar local
// copied out of the position 36/38 (first difference +0x5).
// M3 lane 8 r197 (fast with 0x2008fc 0x200891, control 14): both half extents halved as `/ 2` 14; the second x step as
// `x = product + x` 14; the right corners' x and the lower corners' y written half extent first 14 (all three the same
// code); the pulse query after the half extents 55 (first difference +0x129); the vertical step as `y = y + 50.0f` 14.
// M3 lane 3 r274 (fast with 0x2008fc 0x200891, control 14): 1 to 7 dead initialised locals at the top 14 each, and 0 to 7
// on the bounds-record pointer 12 each (diagnostic, full image: the XMM3/XMM4 pair is not a symbol-count tie); on the
// bounds-record pointer: both half extents ahead of the pulse query 53, the corner array declared at the draw loop's top 12,
// each corner's y stored before its x 20.
// M3 lane 3 r276 (fast with 0x2008fc 0x200891 0x1396c7 0x22a664 0x13927e, control 14): the draw pass's bitmap entry as the
// bitmap header's typed dimensions element (width/height fields) 14; the draw pass in the typed group/sequence/dimensions
// idiom of 0x24e9c7 (bounds as a box2f local copied from `sequence->sprites->bounds`, cast at the draw call) 14 (both the
// same code: the copy source stays ADD); that with the first sprite through a one-use typed pointer 12 (retail's
// `lea esi, [eax + 8]`; only the XMM3/XMM4 pair left; a one-use pointer, not kept), and with the first pass typed the
// same way as well 12 (the pair unchanged); the corners as four chained assignments (`[3].x = [0].x = x - half width`
// and so on) 89 (846 B).
// M3 lane 1 r135 (fast with 0x2008fc 0x200891, control 14): the whole draw iteration as a forceinline (position, entry,
// pulse base, definition, bounds, bitmap index, entry index) helper 14; the half extents declared bare ahead of the pulse
// and assigned after it 14; the stepped position read into `real const` x and y for the eight corner stores 14; the
// occupied mask as `long` 14 (all four the same code); the first sprite record through a block pointer with named top
// and bottom edges ahead of the x corners 30 (x and y move to XMM5/XMM6). Diagnostic: dead computed copies of the pulse,
// of both half extents, or of the first pass's sum, 14 each (extra temporaries do not move the XMM3/XMM4 pair).
// M3 lane 8 r205 (fast with 0x2008fc 0x200891, control 14): the corner array declared after the first x step; each half
// extent written converted size first (`size * (x1 - x0) * 0.5f`); the corners' y written half height first (`h + y`,
// `-h + y`); the first x step as `x = x + pulse * half width`; the half extents read through a `s_float_rect const &` to the
// bounds: 14 each (all the same code: the advance product keeps XMM4, the half-height copy XMM3).
// M3 lane 11 r135 (fast with 0x2008fc 0x200891, control 14; register-masked aligned difference 1, the ADD/LEA copy
// source alone): both x steps through a forceinline (position, half width, pulse) helper 14; the half extents built in
// a two-real aggregate and read back into the two locals 14; the first step through a `real &` bound to the running x
// 14; the first pass's scaled sprite width named where it is computed 14; the first pass's width scale declared ahead
// of the sprite index 14 (all five the same code).
// M3 lane 6 r215 (fast with 0x2008fc 0x200891, control 14): the draw pass's sprite height read through a new trivial inline
// (entry, offset) accessor 14, the width so 14, both 14; both half extents through a new inline (low, high, size) helper 14;
// the pulse pointer written out at each of its three uses (no local) 14 (all five the same code: the advance product keeps
// XMM4 and the half-height's new home XMM3). Re-measured: named upper and lower y after the step 32.
// M3 lane 8 r209 (fast with 0x2008fc 0x200891, control 14): the corners by chained assignment (x0 = x3, y0 = y1, x1 = x2,
// y2 = y3) 89 (846 B); the repeated corner values copied from the corner written first (y1 from y0, x2 from x1, x3 from
// x0, y3 from y2) 30; both passes' bounds through an `s_float_rect const *` to the record's rectangle (pass 1 reading
// x1 - x0 through it, pass 2 copying `*bounds` in a block) 193 (853 B), with the copied corners 193; the corners read
// through a `point2f const &` to the position 14 (same code).
// M3 lane 14 r137 (H2M_FAST with 0x2008fc 0x200891, control 14): the draw pass's mask test as a positive arm 14; the centring
// as `/ 2.0f` 14 (both the same code); the corner y values set ahead of the first x step, the x values after it 37; the draw
// entry pointer formed after the mask test 26; the default bounds declared at the draw loop's top 35. Diagnostics (reverted):
// a live float probe at six places in the draw iteration never moves the advance product off XMM4 (no temp rotation); one
// extra live use of the half height after the corners gives the product XMM3 as retail (the half height then takes XMM5),
// an extra use of the product or of the half width does not, so the open cause is the half height's rank against the
// product. Re-measured: named advance 55.
// M3 lane 2 r125 (H2M_FAST with 0x2008fc 0x200891, control 14; the bounds-record pointer re-measured 12): the half height
// written `0.5f * (span * size)` 14 (same code); on the bounds-record pointer: the four corner x values stored before the
// four y values 87 (846 B); one to three redundant parenthesis pairs around the half width's span, the half height's span,
// the first step's product or the first corner's difference 12 each (twelve forms: the XMM3/XMM4 pair is not keyed on
// expression order); the pulse read through a `real const &` at both steps 12 (same code); the half height computed ahead
// of the pulse query 34 (first difference +0x129).
// M3 lane 8 r211 (fast with 0x2008fc 0x200891, control 14; the first sprite record through a one-use pointer re-measured
// 12, only the XMM3/XMM4 pair left). Diagnostics, restored at once: 0x200891 given one more parameter that its body
// never reads (the link drops such an argument after the caller's common-subexpression pass has counted it; that gave
// retail's scratch-and-copy load in 0x12e290), fed on the 12 form the advance product 12, the half height 12, the
// half width 12, the pulse 12, the lower edge `y + half height` 12, and on this body the advance product 14 (all the
// same code: a dropped second use of a float value does not move the XMM3/XMM4 pick).
// M3 lane 1 r146 (H2M_FAST, control 14): both half extents declared with a dead `0.0f` initialiser ahead of the pulse
// query and assigned after it 17 (the product is then formed in the pulse's register, `mulss xmm0, xmm2`); the pulse so
// declared 14 (same code); the corners read from a `point2f const` copy of the stepped position 118 (866 bytes); the
// default rectangle declared at the draw loop's top, ahead of the mask test 35. Re-measured: a named advance used by both
// x steps 55 (the running x leaves XMM7 and the pulse call sinks below the half extents).
// M3 lane 5 r228 (h2m fast with 0x2008fc 0x200891, control 14): the draw block's five statements (bitmap entry pointer E,
// pulse pointer Q, pulse query P, half width W, half height H) in other orders: E Q P H W 26, Q E P W H 14 (same code),
// Q P E W H 83 (850 B), E Q W P H 28, Q E W P H 28, E Q W H P 55; the draw pass's record pointer named as the first pass
// names its own (one-use there) re-measured 12 (only the XMM3/XMM4 pair left; match-only, not kept).
// M3 lane 3 r290 (H2M_FAST, control 14): the height span named (`(y1 - y0) * height`) and halved at each corner use
// (`span * 0.5f`) 19: the advance product takes XMM3 and the half-height value XMM4 as retail, but the halving is then
// scheduled after the product, so the shared 0.5 takes XMM7 and the running x XMM4; with the bounds-record pointer as well
// 17; the span named ahead of the half width 22; `0.5f * span` at each use 19; the width span named too (half width
// `width_span * 0.5f`) 19. So the pair follows which value is created first, the product or the half height.
// M3 lane 5 r228 (h2m fast with 0x2008fc 0x200891, control 14): the draw block's five statements (bitmap entry pointer E,
// pulse pointer Q, pulse query P, half width W, half height H) in other orders: E Q P H W 26, Q E P W H 14 (same code),
// Q P E W H 83 (850 B), E Q W P H 28, Q E W P H 28, E Q W H P 55; the draw pass's record pointer named as the first pass
// names its own (one-use there) re-measured 12 (only the XMM3/XMM4 pair left; match-only, not kept).
// M3 lane 11 r150 (h2m fast with 0x2008fc 0x200891, control 14): each pass's loop index declared in its own `for` 38
// (first difference +0x2d); the vertical offset applied ahead of the horizontal centring 21; the draw pass's pulse
// pointer formed at the iteration's top, ahead of the bitmap entry, as the first pass does 14; the corner array declared
// at the iteration's top 14 (both the same code); the draw pass's definition lookup ahead of the mask test 31. All
// restored.
// M3 lane 15 r131 (h2m fast with 0x2008fc 0x200891, control 14): the pulse and both half extents declared `real const`
// 14; the first x step written product first (`x = w * pulse + x`) 14; both x steps so 14; the corners as a flat `real[8]`
// array 14; the corner sums written extent first (`w + x`, `h + y`) 14 (all five the same code).
// M3 lane 5 r232 (h2m fast with 0x2008fc 0x200891, control 14; on the draw pass's record pointer, re-measured 12 with
// only the XMM3/XMM4 pair left, unless noted): the four edges named (left, top, right, bottom) after the x step 12; the
// half extents as one `point2f half_size` local 12; both x steps as `pulse * half_width` 12; the corners' half height
// through a `real const &` 12 (all four the same code); the half height computed after the first x step 18 (the
// product then takes XMM3 as retail, but the halving constant moves to XMM7 and the running x to XMM4); the half height
// declared beside the half width and assigned after the step 18; on main, the half height after the step 20. All restored.
// M3 lane 5 r234 (h2m fast with 0x2008fc 0x200891, control 14): the sprite size read through a `short const *` used for
// both the width and the height 121 (853 B); the default bounds set by four assignments 14 (same code), by two chained
// assignments (zeros, then ones) 20; the first x step alone written `pulse * half width` 14; both x steps as plain
// assignments 14 (both the same code). Reading: the zero stays in XMM5 across the whole iteration, so only XMM3/XMM4 are
// free for the advance product and the half-height copy. All restored.
// M3 lane 15 r133 (h2m fast, control 14; the draw pass's record pointer re-measured 12, aligned 12 unmatched rows, only
// the XMM3/XMM4 pair): the half height declared after the first x step 20; that on the record pointer 18 (the product
// then takes XMM3 and the half-height copy XMM4 as retail, but the product is formed ahead of the half height's
// chain, so the shared 0.5 moves to XMM7 and the running x to XMM4); with the corner array declared ahead of the half
// extents as well 18; the x corners, then the half height, then the y corners 92 (846 B). On the record pointer: the
// lower and upper corner points named and the four corners filled from their members 12; the half extents as one
// two-member extent local used by both steps and the corners 12; the stepped y read into a local for the y corners 12
// (all three the pointer form's code).
// M3 lane 14 r147 (h2m fast with 0x2008fc 0x200891, control 14): the advance bound by `real const &` to the product and
// used by both x steps 55; the four corner y values stored ahead of the first x step, the x values after it 37; the half
// height grouped `span * (height * 0.5f)` 87 (846 B); the pulse query between the half width and the half height 28; on
// the bounds-record pointer (re-measured 12, only the XMM3/XMM4 pair left) the advance bound by `real const &` 53. All
// restored.
// M3 lane 15 r135 (h2m fast with 0x2008fc 0x200891, control 14): on this body the four edges named (left, right, top,
// bottom, each used twice) ahead of the corner stores 39 (first difference +0x119); the bitmap test as a positive arm
// around the rest of the draw iteration 14; the half height declared bare ahead of the half width and assigned after it
// 14; the corner array and the draw call in their own block 14; the corner array declared at function scope beside the
// position 14 (the last four the same code). All restored.
// M3 lane 6 r236 (h2m fast with 0x2008fc 0x200891, control 14): both half extents as `0.5f * span * size` 14; only the
// half height so 14; both as `size * 0.5f * span` 14; corners 2 and 3 copying corner 1's and 0's x and corner 3 copying
// corner 2's y 32; the bounds copy source read as a `long` and offset as an integer 14 (the ADD stays). All restored.
// M3 lane 13 r151 (h2m fast with 0x2008fc 0x200891, control 14; the bounds record through a one-use pointer re-measured
// 12): the four corners through a new forceinline (corners, center, half width, half height) helper taking the extents
// by value 14, on the record pointer 12 (same code: the copies fold); the half height's `* 0.5f` as its own statement
// after the first x step 20, on the record pointer 18 (the pair becomes retail's but the 0.5 stays live in XMM7 and x
// moves to XMM4); one function-scope sprite-record pointer shared by both passes 12 (the one-use pointer's code); the
// top and bottom y edges named before the first x step 25, on the record pointer 23; only the left and right x edges
// named after the step 39, on the record pointer 37. All restored.
// M3 lane 12 r191 (h2m fast with 0x2008fc 0x200891, control 14; the bounds-record pointer re-measured 12): on the pointer
// the two half extents in one declaration 12 (same code); the pulse query after both half extents 53; the bitmap record
// pointer formed after the pulse query 81 (850 B); the pulse pointer formed at the draw loop's top 12 (same code). Reading
// of the allocator's ranking on the pointer form: the half-height copy (copy, `y - h`, `h + y` in place) is coloured in the
// first pass and takes XMM3; the advance product is used again after the draw call, so its whole range is split and only
// its draw-block piece is coloured, in the second pass, taking XMM4 (the same 162 as the copy); retail's product takes
// XMM3, so its piece outranks the copy in retail's first pass. A forced-ranking search over 30 decisions found nothing.
// Roasted-Codes (#1508 comment, 2026-11-26; fast reduced-image scores): the named advance with the pulse result bound by
// `real const &` ahead of it 15 (849 B); the query and the centring match, so the named advance's 53 is the pulse query
// sinking below the half extents. With the advance moved after the half height on that body: 12, the same XMM3/XMM4 pair.
// M3 lane 1 r172 (h2m fast with 0x2008fc 0x200891, control 14; the bounds record through a one-use pointer re-measured 12):
// on the pointer form the pair is an exact tie in the allocator: the half-height copy (first pass) and the draw block's
// piece of the advance product (second pass) both rank 162 (a reference cost of 9 in a block of 18 candidates), and the
// copy, coloured first, takes XMM3. A forced-ranking search over the two finds one match: the copy taking XMM4. So one
// reference more for the advance piece, or one fewer for the copy, inside the draw block is what has to move. Forms, on
// the pointer: the corners as four chained assignments (left, top, right, bottom) 87 (846 B), grouped x then y 87 (846
// B); the bottom edge as `local_25 + local_14.y` 12, the right edge as `local_24 + local_14.x` 12; the second x step as
// `local_14.x = local_24 * local_23 + local_14.x;` 12 (the 12s the same code). All restored.
// M3 lane 2 r156 (h2m fast with 0x2008fc 0x200891, control 14; the bounds record through a one-use pointer re-measured
// 12): the XMM3/XMM4 pair is the half-height copy (made when the half height is assigned, so ahead of the first x step)
// and the draw block's piece of the first x step's result; both rank 162 (a reference cost of 9 in a block of 18
// candidates), and on equal rank the one made earlier in the code is coloured first, so the copy takes XMM3. Retail's
// pair needs the x-step piece made ahead of the copy, or one more reference for it in the draw block. Forms on the
// pointer: the first step's product as `local_23 * local_24` 12; the second step as `local_14.x = local_14.x + local_24 *
// local_23` 12; both half extents written size first 12; the bounds copied with memcpy 12 (the 12s the same code);
// corners 1 and 3 copying their y from corners 0 and 2 28; re-measured lane 13's named top/bottom edges ahead of the
// step 23 and named left/right edges after it 37. All restored.
// M3 lane 1 r177 (fast screen with 0x2008fc 0x200891, control 14; the bounds record through a one-use pointer re-measured 12,
// only the XMM3/XMM4 pair left): the advance product bound by `real const &` and used by both x steps, on the pointer 53;
// that with the pulse result bound by `real const &` too 12 (the pair unchanged: the bound temporary stays in a
// register); the advance so bound without the pointer 55; on the pointer the half height bound by `real const &` 12, the
// half width so 12 (both the pointer form's code). Allocator ranking re-read: the copy and the advance piece both rank 162 in the
// draw block (18 candidates), the copy made later is coloured first. All restored.
// M3 lane 1 r178 (fast screen with 0x2008fc 0x200891, both MATCH; control 14; the bounds record through a one-use pointer
// re-measured 12, only the XMM3/XMM4 pair left), all on the pointer: the half height computed ahead of the half width
// 24; the sprite width and height read into named `long` locals converted at the products 12; the two bounds spans
// named ahead of the products 12; the pulse result declared, then assigned 12; both halvings through a file-scope
// `static real const` 0.5 12 (the 12s the pointer form's code). All restored.
// M3 lane 4 r272 (fast screen with 0x2008fc 0x200891, control 14; the bounds record through a one-use pointer re-measured 12).
// Allocator reading on the pointer form: the pair is the half-height local and the draw block's piece of the stepped x,
// both 162 (one block of 18 candidates); on equal rank the value defined first in the block colours first, so the half
// height (defined ahead of the step) takes XMM3. Forms: the running position's address stored to a global after its
// query (diagnostic, reverted) 167 (866 B: the stepped x is then a whole value, still 162 and still second); on the
// pointer with the half height after the step (18, the step then wins XMM3 but the running x takes the free XMM4 and
// the 0.5 XMM7) the 0.5 factor written first in the half height, in the half width, in both, and the step as
// `x = product + x` 18 each (same code); a named advance between the half extents used by both steps 26, with the pulse
// bound by `real const &` 15 (849 B; the product is formed ahead of the height conversion, the pair unchanged); a 600 s
// permuter run on the pointer form, 55 tries, none below 12.
// M3 lane 14 r168 (h2m fast with 0x2008fc 0x200891, both MATCH; control 14). The draw loop through the shared bitmap
// types of bitmap_sequences.h (tag, sequence, sprite bounds, dimensions) 14 (same code). On the sprite pointer form
// (`byte *sprite = *(byte **)(sequence + 0x38);` then its +8 bounds, the first loop's own spelling; 12, only the
// XMM3/XMM4 pair left): allocator reading, the half height and the stepped x's piece before the first call both rank
// 162 (nine reference units in the one draw block of 18 candidates) and the half height, assigned first, colours
// first; a forced ranking with the stepped x one unit higher (163-180) or the half height at 153-161 gives a byte
// match, while one unit lower for the half height (144) lets the rectangle's zero take XMM4 (11). So retail has one
// more counted use of the stepped x ahead of the 0x13927e call, or the half height assigned after the step with its
// product still ahead of the advance. Forms on the pointer: the four edges named 12; the step written `x = x +
// product`, pulse first, product first 12 each; the quad declared ahead of the bounds 12; the quad's sums with the
// half extents first 12 (same code); the half extents as one point2f 12; the edges as an s_float_rect then the quad
// 37 (aggregate-initialised 37); the repeated corners copied from earlier corners 28; a stepped centre local with
// the closing step from it 87 (852 B); the half height after the step 18 (re-measured). All restored.
// M3 lane 14 r169 (h2m fast with 0x2008fc 0x200891, both MATCH; control 14; on the sprite pointer form, 12): the allocator
// ranks the half height (first pass) and the stepped x's piece (second pass) both 162, nine reference units in the one
// block of 18 candidates, neither live elsewhere; the half height wins the tie. Forms: corner [2]'s x sum written half
// width first 14 on main, 12 on the pointer form, corner [1]'s so 12, corner [2]'s x copied from corner [1] 12 (all the
// same code: the sums are canonicalised); the half height computed ahead of the half width 24; the pulse call after
// the half extents 53. All restored.
// M3 lane 4 r276 (fast screen with 0x2008fc 0x200891, both MATCH; control 14, the sprite pointer form 12). Allocator
// reading on main's body: the half-height local is a first-pass candidate (rank 162: its copy, the `y - h` use, the
// in-place `h + y` and one store, nine units in the draw block of 18 candidates); the advance product and the stepped x
// come out of one web that crosses the calls, is not coloured in the first pass and is split, its draw-block pieces
// ranked 144 and 162 in a second pass, so the half height has XMM3 before the x piece is looked at. Retail's pair
// therefore needs the stepped x ranked above 162 in the first pass (not part of a call-crossing web), not only a
// broken tie. Forms: all 47 other orders of the eight corner stores (the 24 corner orders, x first or y first in
// each) best 16 ([0], [1], [3], [2], x first), then 17, 17, 18, 18, 22 (six), 32 and above (846-852 B from 71 up); a
// named advance used by both steps, declared bare between the half extents, ahead of them or initialised after them,
// 55 each on main and 53 each on the sprite pointer form (the pulse call sinks); the same three with the pulse bound
// by `real const &` 14 / 14 / 14 on main and 12 / 12 / 12 on the pointer form (this body's and the pointer form's
// code: where the advance is declared does not move the pair). All restored.
// M3 lane 5 r262 (h2m fast with 0x2008fc 0x200891, both MATCH; control 14, the sprite pointer form 12). Allocator reading
// on the pointer form: the y-plus-half-height value (made from a copy of the half height, pass 1) and the draw block's
// piece of the advance product (pass 2) both rank 162 in the one draw block of 18 candidates; on the tie the one made
// later colours first, and the y value is numbered 240 against the piece's 234. Forms on the pointer form: the stepped
// x read into a `real const` for the corners 12; through a `real &` to the running x 12 (both the same code); the
// stepped x named where it is computed and stored back 87 (852 B); the interface record's five stores moved ahead of
// the x step 91 (852 B), only its two copies moved there 42; the first pass's bitmap entry pointer written into its
// sum (no local) 12, on main 14 (same code). All restored.
// M3 lane 7 r246 (h2m fast with 0x2008fc, control 14). Allocator reading: the pair is the half-height copy that becomes
// `h + y` (pass 1) and the draw block's piece of the stepped x split from the advance web (pass 2), both 162 (nine
// reference units in the draw block of 18 candidates); on the tie the higher creation stamp colours first, the copy's
// 240 against the stepped x's 234. Forms: the four corners through the existing cross-file point2f_set 14 (same code);
// the default bounds declared at the draw loop's top 35; each loop with its own `long` index in its header 38; the
// visibility mask a `long` 14; the pulse pointer formed ahead of the bitmap record pointer 14 (both the same code). All
// restored.
// M3 lane 3 r329 (H2M_FAST with 0x2008fc 0x200891, control 14). Allocator reading re-taken on main's body: the pair is
// the `h + y` sum made from a copy of the half height and the draw block's piece of the advance-product web, both 162
// in the one draw block of 18 candidates; the sum's later creation stamp (240 against 234) wins the tie. Forms: the
// draw pass's mask test as `(mask >> index) & 1` 131 (846 B); the mask bit as `1u << index` in both passes 14; the
// vertical step as `y = 50.0f + y` 14; the pulse delay converted implicitly in the value20 product 14 (the three the
// same code); the draw pass's sprite choice ending in `else continue;` in place of the NONE test 144 (838 B). All
// restored.
// M3 lane 7 r248 (fast screen with 0x2008fc 0x200891, both MATCH; control 14, the sprite pointer form 12). Allocator
// reading on the pointer form: the half-height local and the draw block's piece of the stepped x both rank 162 (nine
// units each: the local its copy, the `y - h` use, the in-place `h + y` and one copy out; the piece its copy from the
// product, the in-place add and two uses), and the tie stamps fall with the order of definition in the block (pulse
// 254, half width 247, half height 240, product 237, stepped x 234), so the earlier-defined half height colours first.
// Retail's pair needs the stepped x defined ahead of the half-height local with the height chain still ahead of the
// product. Forms, all through a new by-value corners helper (not kept): the step and the corners in one forceinline
// helper taking the advance, the half width and the half height as an expression argument (no half-height local) 12 on
// the pointer, 14 on main; the same helper taking the half-height local 12; a corners-only helper called after the step
// with the half height as an expression argument 18 (the after-the-step code); that helper taking the local 12.
// M3 lane 13 r177 (fast screen, control 14; the sprite pointer form re-measured 12). Diagnostic: 1 to 16 referenced
// probe locals (a copy chain from the parameter; the earlier scans used unreferenced locals) 14 at every count, 12 on
// the pointer form (not a symbol-count tie). Forms (main / pointer form): the advance as a member beside the position
// in one address-taken row record, assigned after the half height and used by both steps 55 / 53 (the pulse call
// sinks), with the pulse bound by `real const &` 14 / 12 (same code: the stored advance is forwarded); the upper
// edge named after the step with the lower edge formed in place in the half-height variable 32 / 30; a lower-edge
// local copied from the half height after the step, the upper edge from it, then `+= y` 40 / 38; an upper-edge local
// copied from the half height, the lower edge from it, then the upper edge in place 93 / 91 (846 B); the lower copy
// with the upper edge from the half height 32 / 30; the lower copy with the half-height variable turned into the
// upper edge 32 / 30; both edges named after the step 32 / 30. All restored.
// B541: The bounds-copy source and the horizontal advance and vertical extent registers still differ. Aggregate
// at center 14, translate local corners 138, offset four center copies 181, screen diagonal endpoints 170,
// project horizontal edges 120, project columns 88, advance before translation with sprite record 129, incoming,
// center and outgoing positions 257, diagonal with sprite record 168, shared corner difference 18, difference
// and opposite corner 32, measured half size with corner difference 12, texture diagonal difference 32, texture
// diagonal before pulse 94, texture diagonal to pixel half size 32, half size before cursor step 12, captured
// size at both steps 12, pixel conversion before component halving 32, pixel extents before half-size vector 16,
// vertical measurement after horizontal step 18.
// NOT kept: the one-use sprite record fixes the bounds-copy address at 12, with XMM3 and XMM4 still exchanged.
// Deferred sprite or region before bitmap admission 147/147, after admission 142/142.
// Bounds copy from sprite-block presence before or after admission 101/170. Signed top, left,
// or both texture offsets 35/87/135, both pixel offsets 109, deferred sprite with top offset 147.
// Previous half-step carried to admission or to centering 144/144. Axis intervals at submission
// or admission 177/149, opposing UV corners at submission or measured at admission 176/141.
// Double half or division by 2.0 for the pixel and row spans 138/138. The XMM pair still differs.
// The draw copy and advance/height registers still differ. Measuring sprite spans at selection
// from the source scored 118, from the submitted copy 70, with the shared 2D difference 135.
// A separate optional region for measurement scored 146. Cropping full pixel dimensions scored
// 130, delaying the bounds copy until submission 166, copying during the crop 144. Separate full
// and cropped pixel extents scored 157; submitting the source rectangle directly scored 154.
// M3 lane 5 r270 (H2M_FAST with 0x2008fc and 0x200891; control 14): both x steps written `x = half width * pulse + x`
// 14, with the pulse first (`x += pulse * half width`) 14, the draw rectangle declared ahead of the sequence index read
// 14, the half extents with the size conversion first 14 (the four the same code); the corners' y rows stored before
// the x step and the x rows after it 37. Body unchanged.
// Resolving the bitmap dimensions record after selection for drawing, measuring, or both scored
// 156/209/194. Selecting the record in each sequence arm scored 146 for drawing with an index,
// 234 for measuring, or 259 for both. Recovering the submission ordinal from the bitmap array
// scored 180, with arm-selected or ordinal-selected measurement 258/232. The bounds copy and
// the horizontal advance and half-height registers still differ.
// The bounds-copy address and the two XMM registers for the row advance and half height still
// differ. Layout-cell half size 51, aggregate cell size with sprite record 49, half bitmap
// dimensions 72, normalized half spans 30, vertical UV pivot 76, two-axis UV pivot 90, both
// endpoints measured from the pivot 201, cell boundaries and vertical edges 61, completed cell
// interval 114, row start from accumulated half spacing 165.
// M3 lane 5 r274 (H2M_FAST with 0x2008fc and 0x200891; control 14; the half-height copy and the stepped x's piece
// still tie at 162, the copy coloured first): the corners' x pairs by chained assignment with the y rows separate 89
// (846 B); the y pairs so with the x rows separate 31; both half extents declared bare at the draw loop's top 14; the
// position's y read once into a named local for the four rows 14; the running x bound by reference for the step and
// the corners 14 (the last three the same code). Body unchanged.
// With direct bounds / a named first sprite, scaling the pulse in place in both passes
// scored 111/109, a shared horizontal texture span 77/75, shared pixel size 79/77.
// Reusing the row span for each occupied half step scored 125/123. Continuing it as
// the horizontal anchor 60/58. Scaling the pulse before the final height halving
// scored 87/85. The anchor preserved the length but changed the frame.
// Scaling the cropped pixel vector in place scored 18, or 16 with a named sprite. A distinct
// half extent also scored 16. Scaling the bitmap or crop before conversion scored 96/87,
// the measured diagonal 32. A trailing mask test scored 185 with either bounds form, and
// ending at the last submitted bit 61/59. A measured draw end scored 241, with the trailing
// step conditional 258, and limiting only the step 229. Consuming the draw mask scored 153,
// with a conditional step 181, or 177 with a shifting mask. The bounds-copy source and
// the advance and half-height registers still differ.
// Keeping native half width at full pulse scored 136, testing it before half height 141,
// and applying the saturation test in both passes 255. Idle-tick spacing in draw or both
// passes scored 126/222. Cropping only nonunit spans by axis or by rectangle scored 146/201,
// testing full UV endpoints by axis or by rectangle 196/234, and using unit-span width in the
// measurement with the two draw forms 263/285. The bounds-copy source and XMM3/XMM4 roles still differ.
// M3 lane 16 r222 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Allocator reading: the half-height local
// (later `h + y` in place) ranks 162 in the first colouring pass; the stepped x ranks 180 there but lives across the
// draw calls, so only its draw-block piece is coloured, later, also at 162, and finds XMM3 taken. Forms: both half
// extents as one `real[2]` array 14; the running position as `real[2]` 14; the bounds copy read as `((s_float_rect
// *)(...))[0]` 14; the bounds rectangle declared at function scope and set by four stores 14 (the four the same code);
// the half height built as `0.5f * size` then `*= span` 87 (846 B). Body unchanged.
// With the first sprite named, carrying pixel spans, the vertical UV span, converted height, or
// both vertical inputs across centering scored 18/18/85/18. Cropped or native size pairs scored
// 17/61. The cropped pair recovered the XMM3 step and XMM4 height, with the half factor in XMM7.
// Reflecting the cell boundary after drawing, carrying its distance or its endpoint scored 108 each.
// Reflecting either vertical edge scored 90/85. Cell overhang at one or both edges scored 117/122,
// from the unused pulse fraction 141. Distance from the left edge or anchor scored 190/147.
// Projecting the opposite row by the full height scored 61/59 or 40 before the step. A common
// next position for all or admitted slots scored 120/113, trailing distance 155, shared half-step
// for all or admitted slots 135/148, and common next position with the shared half-step 53.
// Using the rectangle returned by memcpy for sizing and drawing, sizing alone or drawing alone
// scored 14/14/14 from the sprite byte range, 12/12/12 from its named bounds member. Measuring
// texture endpoints in texels on X, Y, both axes, or by point difference scored 114/117/111/135.
// Cropped size and half-size pairs before/after the pulse gave 110/16. Cropped size with a
// separate occupied half gave 68/68. Measuring texel endpoints or a texel interval in both
// passes scored 248/253. NOT kept: the two-point gain still exchanges XMM3 and XMM4.
// M3 lane 1 r200 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Allocator reading re-taken on main's body:
// the half-height local (first pass, tie 240) and the draw block's piece of the stepped x (second pass, tie 234) both
// rank 162 in the draw block of 18 candidates, so the half height colours first. Forms: the half height computed after
// the first x step 20 (the running x then takes XMM4 and the 0.5 factor XMM7); the bottom-edge sums spelled half height
// first 14; the half height declared bare ahead of the half width and assigned in place 14; the first step's product as
// `local_23 * local_24` alone 14 (the three the same code); corners 2 and 3 copying their x from corners 1 and 0 32.
// Body unchanged.
// M3 lane 13 r191 (h2m fast with 0x2008fc 0x200891, both MATCH; control 14; the first sprite through a one-use pointer
// re-measured 12, only the XMM3/XMM4 pair left), all on that pointer: the running position as three reals with the
// advance stored in the third (memory-homed, the pulse bound by `real const &`), diagnostic only, 12 (the same code: the
// spilled product is the same web either way); the half height written at each use with all four corner y values
// stored ahead of the x step and the x values after it 35; named top and bottom edges with no half-height local, after
// the step 38, ahead of it 23 (the hh product then lands in XMM3 and the step in XMM4); the repeated corner values read
// back from corners 0 and 2 / 1 and 0 28. Body unchanged.
// Taking the trailing step from the submitted right or left edge scored 30 after drawing,
// 94/97 before it. Half the submitted width scored 46/161. Interpolating the incoming center
// scored 106, with the outgoing edge 100/104. Retaining the two columns scored 101/106/126.
// Signed local edges scored 126, scaled 175. Splitting the occupied span into two bearings
// scored 150/189/170/123/155/91. Centering the bearings on the texture midpoint scored 236/246.
// Either submitted edge recovered the draw registers but saved the pulse instead of the product.
// M3 lane 11 r206 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Allocator reading on main: the half
// height's copy and the stepped x's draw-block piece both rank 162 (9 units in the draw block of 18 candidates); equal
// ranks go to the value whose first definition comes earlier in the block, and the half height's copy (made where it
// is assigned) precedes the step, so it takes XMM3. Re-measured: the half height computed after the first step 20
// (the pair is then retail's, but the 0.5 factor lives across the step and takes XMM7 and the running x XMM4). Forms:
// the corner array declared at function scope 14; both half extents declared bare at function scope 14 (both the
// same code); the draw loop with its own index copied into `entry_index` 38; the corners written rows 2, 3 first 90
// (852 B); the pulse call after the half extents 55. Body unchanged.
// A two-half cell walk drew at its midpoint for 202/202 or measured height there for 207/210.
// Staging the cell coordinates scored 112. Chaining the top and right edges and copying the
// closing coordinates scored 30, or 28 with the sprite named. Directed rows scored 20, returned
// rows 110, columns 18, shared horizontal or vertical intervals 39/34. A cell scope storing
// the advance, width and pulse, or center scored 153/151/159. Splitting the rows at the tint,
// both state copies or all state scored 37/37/49, directed rows or columns 39/38, and the
// named sprite with a tint split 35. Mapping the unit fan in one or two passes scored 156/197.
// Fixed projected points written or returned scored 14/151, or 12/149 with the sprite named.
// Streaming points or their edge intervals scored 206/196. Half-unit corners with the full
// cropped size scored 17/18, directed edges 25/26, returned symmetric intervals 179/176.
// The 17 recovers the XMM3 advance and XMM4 height but puts the half factor in XMM7 and the
// incoming x in XMM4. NOT kept: the 12 fixes only the bounds-copy address.
// M3 lane 5 r288 (fast screen with 0x2008fc 0x200891, both MATCH; control 14; the first sprite through a one-use
// pointer re-measured 12, only the XMM3/XMM4 pair left). Ledger re-read on main: the half-height local (first pass) and
// the draw block's piece of the stepped x (second pass) both rank 162, nine units in a block of 18 candidates in both
// passes; tie stamps inside one block fall in definition order (pulse 254, half width 247, half height 240, product 237,
// stepped x 234) and rise from block to block, and the higher stamp colours first. Forms on the pointer base: a copy of
// the running x made after the pulse or between the half extents, stepped in place and written back 12/12; the first
// step written inside corner 0's x (`(x += product) - half width`) 12; both steps through a pointer to the position's x
// 12; a lower-edge local copied from the half height after the step and then `+= y`, with the upper edge still from the
// half height 12, the copy made just ahead of the `+= y` 12, the half-height variable itself `+= y` after corners 0 and
// 1 12 (the six the pointer base's code: each copy is merged into its source before allocation; the lower-edge copy on
// main 14, main's code); the lower-edge copy with the upper edge from the copy 18 (the half height then has one use and
// its product sinks below the step: the pair is retail's but the 0.5 factor takes XMM7 and the running x XMM4);
// re-measured both half extents written converted size first 12 (same code). Diagnostic, not retail's code: a test and
// `continue` between the half height and the step, so that the step is defined in a later block, 119 (855 B; the
// block's registers all move). Body unchanged.
// M3 lane 1 r206 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Ledger on main, read with the draw block's
// reference list: before it is cut around the calls the stepped x holds ten units (its copy from the product, the
// in-place add, the two corner uses and the closing step's read) and ranks 180 under the half width's stamp, which is
// retail's order (half width XMM2, stepped x XMM3, half height XMM4); the cut at the first call leaves the closing read
// outside the piece, nine units and 162, level with the half height, whose earlier definition then wins. A tie stamp
// is the place of a value's first plain assignment in the last block that assigns it (an in-place update sets none,
// and later blocks stamp higher); a block where a value is live without a reference lowers its rank by that block's
// count. So retail needs one more register use of the stepped x ahead of the calls, or a half height that is live
// through one more block. Forms: the stepped x in a named local used by the corners and stored back after them 89
// (852 B: the closing step reads the local, which gets a home of its own, and the store to the position is dropped);
// the corners written with the unnamed sum `x + half width * pulse` and the first step stored after them 136 (858 B);
// the half height formed into corner 2's y ahead of the step and read back into the local after it 96 (853 B: the
// read is forwarded, the staged value lives across the step and every draw register moves); the corners through a
// by-value helper with the step written as its x argument and the half height as an expression argument, with the
// parameters in either order 20/20 (849 B, one code: the height chain is formed after the step, so the pair is
// retail's but 0.5 takes XMM7 and x XMM4). Body unchanged (14).
// M3 lane 2 r192 (fast screen with 0x2008fc 0x200891, both MATCH; control 14; the bounds record through a one-use pointer
// re-measured 12). Ledger on the pointer base, the draw block's first-pass list read use by use: both half extents are
// built in place on the bounds record's x1/y1 values and copied into their locals; the product is a copy of the half
// width multiplied in place, the stepped x a copy of the product added to in place, and the closing step adds x into
// the product and copies the sum to the running x. Half height: its copy 1, the upper edge 1, the lower sum in place
// 6, that sum's copy out 1 = 9; the stepped x's draw piece: its copy 1, the sum in place 6, the left edge's copy 1,
// the right sum 1 = 9 (the closing read is cut off behind the calls); 18 candidates in the block in both passes, so
// 162 each and the earlier definition wins. Forms on the pointer base: the half height held in the first pass's
// width-scale local, declared at function scope, 81 (852 B: y moves to XMM5 and the running x to XMM6); held in the
// first pass's width sum 81 (852 B, the same); the half width in the width-scale local 75 (852 B); both extents in
// those two locals 94 (855 B); the half height built in place in a second local ahead of the step (`= y1 - y0; *=
// height; *= 0.5f;`) and copied into the half-height local after the step 18 (849 B: the two multiplies still sink
// below the step, so the pair is retail's but the 0.5 factor takes XMM7 and the running x XMM4). Body unchanged.
// M3 lane 14 r199 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Allocator view on main: the half height
// (cost 9, priority 162, stamp 240) and the stepped x's draw-block piece (cost 6, priority 162, stamp 234) tie, and the
// higher stamp colours first (XMM3, then XMM4). Forms: the position's y read into a per-iteration local
// for the four corner y values, declared just ahead of the first x step 14, ahead of the pulse query 14, at the loop
// body's top 14, after the step 14 (all four the same code: the copy folds into the position read); the first of them
// with the bounds record through a one-use pointer 12 (the pointer's own gain, the XMM3/XMM4 pair unchanged). Body
// unchanged.
// M3 lane 2 r194 (fast screen with 0x2008fc 0x200891, both MATCH; control 14): the four corners as one aggregate initialiser
// 14; the draw pass's pulse pointer formed at the loop body's top (the first pass's place) 14; the corner array declared
// at the loop body's top 14 (the three the same code); the corners' four x values written ahead of their four y values 89
// (846 B); the first step's product as `pulse * half width` with the closing step's unchanged 14, the closing step's alone
// so 14 (both the same code: the two products are still merged). Body unchanged.
// M3 lane 7 r274 (fast screen with 0x2008fc and 0x200891 MATCH each run; control 14). Left: the bounds copy's
// `mov esi, [eax+0x38]; add esi, 8` (retail loads EAX and uses `lea esi, [eax+8]`) and the XMM3/XMM4 pair (the stepped
// x against the half-height copy, a 162/162 tie decided by definition order). Forms: the height span named ahead of the
// x step with the half height finished after it 20 (the product takes retail's XMM3, but the two height multiplies sink
// below the step); the draw pass's bounds record named like the first pass's (a byte pointer to the record, copy from
// +8) 12 (only the bounds copy; one-use, a gain under 4, not kept); both 18; on the record form, the half height bound
// to a const reference after the step 12 and the first x step through a `real &` to the position's x 12 (both the same
// code as the record form). Body unchanged.
// M3 lane 1 r213 (fast screen with 0x2008fc 0x200891, both MATCH; control 14). Forms: the first step written `x = x +
// product` 14, `x = product + x` 14, both steps so 14; corners 1/2 written half width first and corners 2/3 half height
// first 14, the y pair alone 14 (all the same code); corner 3 copied from corners 0 and 2 32, corner 2's x and corner 1's
// y copied from corners 1 and 0 30, both copy sets 30 (the rectangle's upper loads swap XMM1/XMM2, the stepped x keeps
// XMM4); a file-local inline sprite-bounds getter (the sprite record read into a local inside, the rectangle at +8
// returned) in the draw pass only 12, in both passes with the first pass's named record replaced by two getter calls 12
// (the bounds copy retail's, the first pass unchanged, the pair unchanged; the gain is the getter's one-use local, so not
// kept), in both passes through a named rectangle pointer 188 (851 B); the getter as one expression 14 (draw pass), 188
// (both). Body unchanged.
// M3 lane 13 r204 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). The allocator ranks the half-height copy and
// the stepped x's draw piece level (162 each, cost 9 among 18 candidates in the draw block); the half height's defining
// statement comes later, so it colours first. Forms: the draw pass's sequence index read from the entry at each use (no
// short local, as the first pass) 14; the half height in two statements (`span * size`, then `*= 0.5f`) 14; both half
// extents so 14; the bounds copied with `memcpy` from the record's +8 14 (the four the same code: the source stays `add
// esi, 8`); the sprite size read through a `short const *` to its width/height pair 121 (853 B). Body unchanged.
// M3 lane 2 r205 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the bounds record through a
// one-use pointer rebuilt 12). Ledger re-read on main: the whole stepped x ranks 180 in the first pass (ten units, the
// closing step's read included) but it is live across the calls, so only its piece ahead of the first call is
// coloured, re-costed at nine units: 162 against the half height's 162, and the stamps (blocks ascending, inside a
// block the earlier assignment higher) give the half height the first pick. The product's piece ahead of the calls
// has eight units (144); two more counted uses of it would also do. Forms on the pointer base: the stepped x in a
// named centre local stored back at once, the corners from the local 87 (852 B); both half extents `const` 12; the
// stepped x copied into a local after the first step and the closing step from that copy 12 (both the same code: the
// copy is propagated); the corners built in place (`= x; -= half width`, `= half width; += x`, the repeated ones
// copied) 28 (849 B: the bounds' x1/y1 homes swap XMM1/XMM2, the pair unchanged); corner 3's y copied from corner
// 2's 12 (same code). Body unchanged.
// M3 lane 5 r301 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). A forced-ranking search on the
// bounds-record pointer form (12) over 40 decisions finds nothing below 12 (the best single decisions, the stepped x's
// piece raised one stamp or a pick moved, give 18), so the XMM3/XMM4 pair needs more than one decision. Forms: each
// corner's y stored ahead of its x 22; the half extents written `0.5f * (span * size)` 14; the half height in a `{}`
// scope that closes after the corners 14; the corner array declared ahead of the pulse query 14 (the three the same
// code); the corners built from a `point2f` copy of the stepped position 118 (866 B). Body unchanged.
// M3 lane 2 r207 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the bounds record through a
// one-use pointer rebuilt 12). Allocator view on that 12 form: the half-height copy (priority 162, stamp 240) and the
// stepped x (162, stamp 234) tie and the earlier stamp takes XMM3. Forms, on main / on the 12 form: both spans named
// (`x1 - x0`, `y1 - y0`) ahead of the half extents 14/12; each span named just ahead of its own half extent 14/12; the
// bitmap's pixel width and height read into `short` locals 14/12 (the five the same code as their base); the pixel
// sizes converted into named reals 85/83 (846 B); the two sizes through a `short *` to the width 121/119 (853 B).
// Body unchanged.
// M3 lane 16 r248 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Ledger on main: the half-height
// copy and the stepped x's draw piece both rank 162 (reference cost 9 among 18 candidates) and the half height's stamp
// (240 over 234) gives it XMM3. Forms: the corners written 0, 3, 1, 2 18 (the stores follow the source, the pair
// unchanged); the half extents `/ 2.0f` 14; the default rectangle set member by member 14; the corner array declared
// ahead of the first x step 14; the half extents declared together and assigned after 14 (the four 14s the same code).
// Body unchanged.
// M3 lane 8 r292 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Forms: the corners through a
// file-local inline helper taking the centre as a `point2f` by value 118 (866 B); the corners from a named `point2f`
// copy of the position 118 (866 B; both copy the position through memory); the default rectangle declared ahead of
// the sequence index 14; the corner array declared ahead of the pulse query 14; the half extents halved in place
// after both spans (`*= 0.5f`) 14 (the three the same code). Body unchanged.
// M3 lane 7 r286 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the bounds record through a
// one-use pointer rebuilt 12). Reading on the 12 form: one allocator decision alone (the half height in XMM4) is a
// byte match, so only the 162/162 tie is left, and its two ranks come from different costing passes. The half height
// is costed in the first pass and the stepped x's draw piece in the second, each as nine units times the number of
// float candidates referenced in the draw block in that pass. Both counts are 18 here: the first pass counts the 2.0
// factor (a single-use constant whose load is hoisted to the loop's pre-header; it is counted but never ranked, and
// gone by the second pass), the second counts the product's second piece behind the calls instead. One candidate
// fewer in the first pass, or one more in the second, ranks the stepped x first (162 against 153 with the zero at 152,
// or 171 against 162). Diagnostic, not retail's code: the 2.0 factor replaced by a second read of the rate 44 (848 B)
// with the XMM3/XMM4 pair retail's. Forms on the 12 form, the first four on the `value20` line: the factor as the
// double literal `2.0` 69 (841 B: an x87 multiply, the pair retail's); as the integer `2` 12; as `/ 0.5f` 12; the
// product named and added to itself 12 (the three the same code: each becomes the same hoisted 2.0f); the pre-loop
// half written `/ 2.0f` 12 (same code). Body unchanged.
// M3 lane 5 r307 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Forms: the pulse-rate line with the
// factor ahead of the rate (`delay * 2.0f * rate`) 14; the default rectangle declared ahead of the bitmap index 14; the
// bounds copy's source read as `real *` plus 2 14 (the three the same code); each loop declaring its own index 38; the
// four corner edges named (left, right, top, bottom) after the first x step 39. Body unchanged.
// M3 lane 14 r212 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Forms: the pulse-rate line grouped
// `delay * (rate * 2.0f)` 60 (852 B); with the factor first, `2.0f * delay * rate`, 14; both half extents as `span *
// 0.5f * size` 14; the draw pass's body under `if (bitmap_index != NONE)` in place of the `continue` 14; only the first
// x step through a `point2f *` to the position 14 (the four 14s the same code); the draw pass's bitmap index as `short`
// 157 (847 B). Body unchanged.
// M3 lane 12 r244 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). The draw pass's sprite pointer
// named as the first pass names it (`byte *` to the first sprite, the bounds read at +8) 12 (the copy source becomes
// retail's `lea esi, [eax + 8]`; a one-use pointer, not kept); allocator reading on it: the half-height copy and the
// stepped x's piece both 162 (one block, 18 candidates, passes 1 and 2), the copy's later stamp (240 against 234) takes
// XMM3. On that 12 form: value20 with the rate first 12; value1c with the table factor first 12; both half extents `real
// const` 12; the pulse `real const` 12; the pulse pointer formed by array index 12 (the five the same code). Body
// unchanged.
// M3 lane 6 r304 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14): the half height computed after
// the first x step 20 (the first pass's x moves to XMM4); that with the draw pass's sprite pointer named as the first
// pass names it 18 (the step product then takes retail's XMM3 but is scheduled ahead of the half height); the step
// product named once and added at both x steps 55, with the named sprite pointer 53; the draw pass's pulse pointer
// formed at the top of its loop body, as the first pass forms its own, 14 (same code). Body unchanged.
// M3 lane 7 r288 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Forms on the draw state stores
// that follow the corners: all five moved ahead of the half extents (after the pulse query) 165 (859 B); `value18` stored
// first 23; `value1c` ahead of `value20` 55 (850 B); `field_c` ahead of `field_0` 38; and the shared entry index typed
// `short` 223 (858 B). Body unchanged.
// M3 lane 12 r246 (reduced-image screens with 0x2008fc 0x200891, both MATCH; control 14, the sprite pointer form rebuilt
// 12). Ledger on the 12 form, the draw block's candidates listed: the first costing pass references 18 float values
// there (the pulse, the bounds' x1, x0, y1 and y0, the 0.5, both half extents, the product, the stepped x, the running
// x, y, the four corner values, the zero and the 2.0 factor), the second 18 as well (the 2.0 factor gone, the product
// with a second piece behind the calls); the bounds' x0 and y0 are counted in both though they stay memory operands.
// The half height (first pass) and the stepped x's piece (second pass) hold nine units each, 162 against 162, stamps
// 240 against 234. Forms on the 12 form: the pulse rate read into a named local ahead of the `value20` product 12;
// the corners as a flat `real[8]` 12 (both the 12 form's code); the running position as two plain `real` locals copied
// out of the queried point ahead of the loop 36, only y so 34, only x so 36 (849 B each: the locals get homes of
// their own, frame 0x54, and the XMM3/XMM4 pair is unchanged). Body unchanged.
// M3 lane 8 r298 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). The pulse-rate factor as a
// file-scope `static real const` 2.0 14, the same without `static` 14, with the draw pass's sprite pointer named as the
// first pass names it 12 (the constant still folds to the literal and is hoisted to the loop's pre-header, a candidate
// with no register, so the half height (162, stamp 240) still ties the stepped x (162, stamp 234) and takes XMM3); the
// sprite read through a new record with the bounds at +8 (`(*(record **)(sprite + 0x38))->bounds`) 14, with the named
// factor 14 (the bounds copy stays `add esi, 8`). Body unchanged.
// M3 lane 5 r312 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12, only the XMM3/XMM4 pair left). Allocator view on the 12 form re-read:
// the half-height local (first pass, stamp 240) and the stepped x's draw piece (second pass, a piece of the candidate
// stamped 234) both rank 162 in the draw block's 18 candidates; a piece keeps its parent's stamp. Forms on the 12
// form: the pulse delay in a named `char` ahead of the rate product 12; the two pixel sizes through explicit `(long)`
// casts 12; the pulse declared at function scope 12; the 0.5 as a function-scope `real const` used by the pre-loop
// half and both half extents 12 (the four the 12 form's code); the table index read into a named local for the
// colour lookup's call and the table factor 80 (850 B, first +0x5: the local is kept across the calls). Body
// unchanged.
// M3 lane 2 r216 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). Allocator view on main: the half height and the stepped x's draw piece
// both rank 162 among the draw block's 18 candidates, the half height's later stamp (240 against 234) takes XMM3. Forms
// on the 12 form: the later corners copied from the earlier corner members 28; the four edges named in every row 12;
// the first x step written `x = x + product` 12; the corner array declared at the top of the draw loop's body 12; the
// stepped position read into named x and y for the corners 12 (the four 12s the same code). Body unchanged.
// M3 lane 5 r314 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). Forms on the 12 form: the half height built in two steps on its own local
// (`= span * height; *= 0.5f;`) 12; both half extents so 12; the first step's product in a named one-use local 12; the
// half-height local declared `register` 12; the closing x step's product written pulse first 12 (the five the 12 form's
// code: the half height still colours ahead of the stepped x). Body unchanged.
// M3 lane 2 r218 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Forms on main: the draw extents
// read through `s_float_rect const &` bound to the rectangle 14; the corners read through `point2f const &` bound to the
// running position 14; the four corners through a file-local inline (corners, centre, half width, half height) 14 (the
// three the same code); the queried point in a local of its own with the running position a by-value copy of it 165
// (861 B); the rectangle copied from a `s_float_rect const &` bound to the sprite's bounds, in a block of its own, 100
// (851 B). Body unchanged.
// M3 lane 16 r259 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). On the 12 form the half height's copy (stamp 240) and the step product's
// piece (stamp 234) both rank 162 in the draw block; a forced-ranking search over 16 decisions found nothing else below
// 12. Forms: on the 12 form the four corner y values written ahead of the x step and the x corners 35 (first +0x119), the
// same on main 37; on the 12 form both x steps with the pulse first 12, the first x step as `x = product + x` 12 (both the
// 12 form's code); on main the bounds copied with memcpy 14 (same code). Body unchanged.
// M3 lane 13 r224 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14). Every tag-block element read in
// both passes (the entry table, the sequence, the frame and the sprite) through one file-local element accessor
// taking the block's address, the index and the element size: returning the sum directly 14 (same code: the frame's
// address still folds into the load, `add esi, 8`); with the element held in a local inside 12 (the bounds copy becomes
// retail's `lea esi, [eax + 8]`; the XMM3/XMM4 pair is left); that accessor on a typed two-member block view (count,
// address) 12 (same code); on the 12 accessor form, the `value20` seconds through a file-local ticks-to-seconds inline
// taking a `real` with a local inside, then doubled, 12 (same code); the corners' shared values written as chained
// assignments (`[0].x = [3].x = x - half width` and so on) 87 (846 B). Allocator reading on the accessor form: the
// `h + y` sum (pass 1, 9 units x 18 candidates, stamp 240) still ties the stepped x's draw piece (pass 2, 9 x 18, stamp
// 234). Body unchanged.
// M3 lane 15 r219 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). Aimed at the tie's stamp (a value defined twice takes its last
// definition's stamp): the half height assigned the span times the pixel height ahead of the first x step and halved
// in place (`*= 0.5f`) after it 20, on the 12 form 18 (the step product then takes retail's XMM3 and the half-height
// copy XMM4, but the whole height chain is scheduled after the product, the 0.5 moves to XMM7 and the running x to XMM4);
// the `value20` product stored and then doubled in place (`value20 *= 2.0f;`) 14, on the 12 form 12; written
// `2.0f * (delay * rate)` 14 (the three the same code as their base). Body unchanged.
// With a named first sprite in the draw pass, doubling integral/real ticks before
// applying the rate 22/15, adding two periods in a local/inline 58/58. Across the colour call,
// combined ticks 97, real ticks 86, seconds 84, full interval 88. Taking ticks/seconds with the
// pulse 101/152, seconds before the pulse 151, ticks and both periods with the pulse 166.
// The pointer fixes the copy. Real ticks move the multiply before the clock load but still swap XMM3/XMM4.
// M3 lane 13 r227 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). Allocator view on the 12 form: the half height's copy (pass 1, stamp
// 240) and the product/stepped x piece (pass 2, stamp 234) weigh 9 each (a copy or a store 1, a source operand 1, an
// in-place add 3 + 3) over the draw block's 18 candidates, 162 each, so the stamp decides. Forms on the 12 form: the
// draw pass's pulse pointer formed at the top of the loop body, ahead of the mask test, 12; the half height computed
// ahead of the half width 24 (first +0x220); the three draw values declared bare ahead of the pulse call and assigned
// in place 12; the closing x step through a product named after the corners 12; the corner array declared beside the
// running position at function scope 12 (the 12s the 12 form's code). Body unchanged.
// M3 lane 16 r265 (reduced-image screen with 0x200462 alone; control 14, first +0x1cb; the 12 form rebuilt 12, first
// +0x257, where retail's x step product takes XMM4 and the half-height copy XMM3, ours the reverse). On the 12 form: the
// half height kept unhalved and halved at each corner 17 (first +0x129); the corners' y members stored first 86 (846 B);
// top and bottom named ahead of the x stores 30; the corners stored as chained pairs, bottom first, 41; the x step's
// product named before the step 12; the step written `x = x + local_23 * local_24` 12 (both the 12 form's code). Body
// unchanged.
// M3 lane 13 r229 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14; the draw pass's sprite pointer
// named as the first pass names it rebuilt 12). On the 12 form: the lower corners' y written `half height + y` 12; the
// right corners' x written `half width + x` 12; both 12 (the three the 12 form's code: the sums are canonicalised);
// the bottom and top edges named, bottom first, after the x step 89 (846 B), ahead of the x step 85 (846 B). Allocator
// view re-read on the 12 form: the half height's copy (162, stamp 240) and the step product (162, stamp 234) still
// tie in the 18-candidate draw block. Body unchanged.
// AC690: +0x1cb sprite load, then half height and horizontal step have XMM3/XMM4 exchanged.
// The full nine-pulse row, both tag references and shared bitmap records 12 (+0x257). Named falling
// phase or modulated fade field 12/12. User gain at fade or interval 12/12, at colour or pulse 88/119,
// stored first 60. Falling phase at colour or pulse 214/235, combined fade at colour 208.
// Double phase or gain 16/42. Double final interval product or half-second division 69/69 (step in XMM3
// but 841 B), clock 75, enabled pulse 120, spacing 139, pixel extents 125. NOT kept: types, two-point gain.
// M3 lane 2 r227 (reduced-image screen with 0x2008fc 0x200891, both MATCH; control 14, first +0x1cb). Forms on main:
// the rectangle declared at function scope and set member by member in the loop 14 (same code); the y step ahead of the
// x step before the draw loop 21 (first +0x114); both half extents computed ahead of the pulse call 55; the pulse call
// ahead of the bitmap record pointer 83 (850 B); the closing x step moved ahead of the draw call 97 (843 B, frame
// 0x4c), ahead of the draw state stores 98 (843 B: the stepped x then lives through the calls in a register and the
// product's home goes). Body unchanged.
// With the draw sprite named, the existing per-user field, grouping the tint and
// default point, adding the zero, grouping the two pulse fields, all three scalars,
// all state or state with submission 12 each. Using planar_scale for the half size
// at the first step, out of place / in place / returned pointer 16 each, named
// advance 110, scaling after the step / at corner 0 / in vector2d_from_points2d
// 175 each, negative half offset 87. Far / near / both texture endpoints as scalars,
// points or intervals across the pulse 12 each, far pair at admission 12. Two
// real_bounds members 12, sizing by value / pointer 141/12.
// Pulse measurement returning the step with width / both extents 26/53, writing
// step / scale 53/12. Centering during the width measurement 22 (step XMM3, height
// XMM4 but pulse after width and half in XMM7), with both extents returning /
// writing step 53 each. Shared row width on full / half spans 122/26.
// Returning or writing the trailing step from the draw, or returning x with the
// center already in place 12 each. Both shifts in the draw taking x and y, with
// measured extents / bitmap 87/36 (frame 0x54). The XMM3/XMM4 swap on 12 runs
// from 0x2006b7 through 0x200708. NOT kept: one-use sprite pointer, two-point
// gain. The copy at 0x20062c still uses ADD in this body.
// On the named sprite at 12, doubling the converted delay in the state /
// repeating both terms 12/12. Converting the pulse twice / once / doubling in
// the state or the scalar 12/12/12/12. Wider sum / conversion result 69/69
// (841 bytes), component_time_step with multiply / sum and half-second
// units 12/12/12. Centering during measurement and returning the height
// with width saved / written first / height measured last 18/18/18, returning
// width 18. Returning x from cursor / value / with extent point 12/12/12,
// returning the extent point 130. Pulse in the same measurement with height /
// height from width output / width returned 18/18/18. On 18 the stepped x and
// height take XMM3 and XMM4 but the product precedes the height conversion.
// Vertical edges across the first step, top / bottom first 14/38, only one
// named 14/85, bottom at the second row 14. Top / bottom first in an interval
// 14/38, rectangle 14/85, shared row vertices 29/87.
// Returning x after building the vertices from cursor / coordinates / in
// place 87/87/87, taking the advance with cursor / coordinates 87/87,
// half-size point / vector2d_from_points2d 87/83, including size / size in
// place / pulse 101/101/101. On 12 only the XMM3/XMM4 swap remains at
// 0x2006b7-0x200708. NOT kept: one-use sprite pointer, two-point gain.
// AC702 still differs at the sprite address (+0x1cb) and XMM3/XMM4 (+0x257). With the first
// sprite named, copying the texture intervals separately/together before or after
// the pulse scored 141/125 both ways. Selecting intervals and assembling the rectangle
// at the pulse, corners or colour scored 165/178/183. Signed diagonals projected
// before/after centering by top, right, bottom or left edge scored 101/106, 152/157,
// 151/148, 105/107. External factors 2, 1, 0.5, 2 and 0.5 together or all three scored 12 each.
// Accumulating two intervals in the timing field reading both inputs, only the clock
// or only the delay twice scored 64/68/65 (XMM3 advance, extra store). Summing before
// the store scored 12 each. NOT kept: one-use sprite pointer, two-point gain held as a patch.
// @retail 0x200462
void function_200462(long arg_0)
{
    byte *local_0 = (byte *)g_510c4c + arg_0 * 0x6c;
    real local_2 = 0.0f;
    dword local_3 = 0;
    long entry_index;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        s_interface_pulse *local_6 = (s_interface_pulse *)(local_0 + 0x2c) + entry_index;
        byte *local_5 = *(byte **)((byte *)g_510c94 + 0x404) + entry_index * 0x1c;
        if (*(long *)(local_5 + 4) == NONE || *(long *)(local_5 + 0xc) == NONE ||
            (!local_6->delay && !local_6->ticks))
            continue;
        byte *local_7 = g_4e3b44[*(long *)(local_5 + 4) & 0xffff].bytes;
        long sprite_index = NONE;
        real local_9 = 1.0f;
        if (*(short *)(local_5 + 0x10) >= 0 && *(short *)(local_5 + 0x10) < *(long *)(local_7 + 0x3c))
        {
            byte *local_10 = *(byte **)(local_7 + 0x40) + *(short *)(local_5 + 0x10) * 0x3c;
            sprite_index = *(short *)(local_10 + 0x20);
            if (*(long *)(local_10 + 0x34) > 0)
            {
                byte *local_11 = *(byte **)(local_10 + 0x38);
                local_9 = *(real *)(local_11 + 0xc) - *(real *)(local_11 + 8);
            }
        }
        else if (*(short *)(local_5 + 0x10) == 0 && *(long *)(local_7 + 0x3c) == 0 && *(long *)(local_7 + 0x44) > 0)
            sprite_index = 0;
        if (sprite_index != NONE)
        {
            local_3 |= 1 << entry_index;
            real local_12 = function_2008fc(local_6, true);
            byte *local_13 = *(byte **)(local_7 + 0x48) + sprite_index * 0x74;
            local_2 += local_12 * ((real)*(short *)(local_13 + 4) * local_9);
        }
    }
    point2f local_14;
    function_1396c7(4, &local_14);
    local_14.x -= local_2 * 0.5f;
    local_14.y += 50.0f;
    for (entry_index = 0; entry_index < 9; entry_index++)
    {
        byte *local_16 = *(byte **)((byte *)g_510c94 + 0x404) + entry_index * 0x1c;
        if (!(local_3 & (1 << entry_index)))
            continue;
        byte *local_17 = g_4e3b44[*(long *)(local_16 + 4) & 0xffff].bytes;
        short local_18 = *(short *)(local_16 + 0x10);
        long bitmap_index = NONE;
        s_float_rect local_19 = {0.0f, 1.0f, 0.0f, 1.0f};
        if (local_18 >= 0 && local_18 < *(long *)(local_17 + 0x3c))
        {
            byte *local_20 = *(byte **)(local_17 + 0x40) + local_18 * 0x3c;
            bitmap_index = *(short *)(local_20 + 0x20);
            if (*(long *)(local_20 + 0x34) > 0)
                local_19 = *(s_float_rect *)(*(byte **)(local_20 + 0x38) + 8);
        }
        else if (local_18 == 0 && *(long *)(local_17 + 0x3c) == 0 && *(long *)(local_17 + 0x44) > 0)
            bitmap_index = 0;
        if (bitmap_index == NONE)
            continue;
        byte *local_21 = *(byte **)(local_17 + 0x48) + bitmap_index * 0x74;
        s_interface_pulse *local_22 = (s_interface_pulse *)(local_0 + 0x2c) + entry_index;
        real local_23 = function_2008fc(local_22, true);
        real local_24 = (local_19.x1 - local_19.x0) * (real)*(short *)(local_21 + 4) * 0.5f;
        real local_25 = (local_19.y1 - local_19.y0) * (real)*(short *)(local_21 + 6) * 0.5f;
        local_14.x += local_24 * local_23;
        point2f local_27[4];
        local_27[0].x = local_14.x - local_24;
        local_27[0].y = local_14.y - local_25;
        local_27[1].x = local_14.x + local_24;
        local_27[1].y = local_14.y - local_25;
        local_27[2].x = local_14.x + local_24;
        local_27[2].y = local_14.y + local_25;
        local_27[3].x = local_14.x - local_24;
        local_27[3].y = local_14.y + local_25;
        g_4e6950.field_0 = *function_13927e(g_4b9ed8);
        g_4e6950.field_c = *g_468720;
        g_4e6950.value18 = 0.0f;
        g_4e6950.value20 = (real)local_22->delay * g_510c54->rate * 2.0f;
        g_4e6950.value1c = function_200891(local_22, false) * g_4e69c0[g_4b9ed8];
        function_22a664((s_widget_quad_2b11 const *)local_27, &local_19,
            *(long *)(local_16 + 4), bitmap_index, *(long *)(local_16 + 0xc));
        local_14.x += local_24 * local_23;
    }
}
