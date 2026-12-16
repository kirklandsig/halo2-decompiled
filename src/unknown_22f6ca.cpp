// @flags /O1 /Oi /arch:SSE /Gr
/* UNKNOWN_22F6CA.CPP: building a screen from its definition:
   its title and subtitle, its panes (their buttons, list, texts, bitmaps,
   models and widget groups) and the widgets of its widget set */

#include "unknown_11c920.h"
#include <string.h>
#include "screen_widgets.h"
#include "unknown_19b516.h"
#include "unknown_234c64.h"
#include "unknown_2312b4.h"

s_screen_definition *function_22f871(c_class_1473c9 *screen);
void function_08cc20(struct s_name_buffer *buffer, const wchar_t *name);
void function_253765(c_text_widget_45a5e0 *widget, short index, s_text_block const *definition);
void function_2538a6(c_text_widget_45a5e0 *widget, short value04, short font, short flags, color4f const *color, s_widget_bounds const *bounds);
void function_253bc9(c_text_widget_458940 *widget, long subtitle_type);
void function_253cff(c_class_19b8b1 *button);
void function_24bc12(c_class_1474e8 *list, bool remove_extra);
c_widget_45adf0 *function_2baf38(c_class_1a2c81 *parent, s_widget_block_24 *definition);

/* ---- the widgets a pane holds ---- */

// @retail 0x22f9bf
c_text_widget_45a5e0 *function_22f9bf(c_class_1473c9 *screen, long index, s_text_block *definition)
{
	c_text_widget_45a5e0 *text;

	if (definition->flags & 0x10)
	{
		text = new c_text_widget_32(screen->user_flags);
	}
	else
	{
		text = new c_text_widget_458940(screen->user_flags);
	}
	if (text)
	{
		text->m6c = true;
		screen->add_child(text);
		function_253765(text, (short)index, definition);
	}
	return text;
}

// @retail 0x22fa30
c_class_1a2c81 *function_22fa30(c_class_1a2c81 *parent, s_bitmap_block *definition)
{
	c_class_2b01eb *bitmap = new c_class_2b01eb(definition);

	if (bitmap)
	{
		bitmap->m6c = true;
		parent->add_child(bitmap);
	}
	return bitmap;
}

// @retail 0x22fa5b
c_class_1a2c81 *function_22fa5b(c_class_1a2c81 *parent, s_model_block *definition)
{
	c_class_2b0b5e *model = new c_class_2b0b5e(definition);

	if (model)
	{
		model->m6c = true;
		parent->add_child(model);
	}
	return model;
}

// @retail 0x22fa7d
c_widget_45ad18 *function_22fa7d(c_class_1473c9 *screen, long index, s_widget_block_18 *definition)
{
	c_widget_45ad18 *widget = new c_widget_45ad18(index, definition);

	if (widget)
	{
		s_widget_point origin;

		widget->m6c = true;
		screen->add_child(widget);
		memset(&origin, 0, sizeof(origin));
		widget->place(&origin);
	}
	return widget;
}

/* removes and deletes the screen's own widgets (not its title and
   subtitle), before its pane is built again */
// @retail 0x22fba9
void function_22fba9(c_class_1473c9 *screen)
{
	c_class_1a2c81 *widget = screen->child;

	while (widget)
	{
		c_class_1a2c81 *next_widget = widget->next;

		if (widget->type > 1 && widget->type > 5 &&
			(widget->type != 6 || widget != &screen->title && widget != &screen->subtitle))
		{
			screen->remove_child(widget);
			widget->v2();
			if (widget->m6c)
			{
				widget->~c_class_1a2c81();
				function_1a4826(widget);
			}
		}
		widget = next_widget;
	}
}

/* the widgets of the current pane: bitmaps, groups, texts and models */
// score 23 (was 23): the text loop's offset reset is mov where retail has and, the model loop's
// the other way, and the model loop copies the screen to eax before reading its animation type
// (retail uses esi, the call's register argument, directly; both copy it in the text loop).
// Tried: the text definition as pointer arithmetic, the text loop as a while, a model
// definition local, a named animation type, the model helper taking the screen type: all 23.
// Round 45: own counters for the text loop or the model loop, the text result typed as the
// helper's return type, the text test nested, the inner counter declared with i: all 23.
// Round 11 (lane 18): the four alike loop bodies (bitmaps, block-24, block-18, models) through one
// shared inline helper 187 (kept out of line under /O1), as __forceinline 23 (identical code); the
// block-18 element read at each use (no block pointer) 61; `long i = 0;` declared before the pane
// lookup 25 (the text loop's reset becomes retail's `and`, but the zero moves above the pane call),
// with the model loop's own counter as well 25; the text result declared once before its loop 23;
// `animating` declared before the pane test 23.
// Round 101: the inner counter initialized at declaration 23; concrete block-24 or block-18 result
// types 23 each; implicit model index store 23; text or model preincrement 23 each; a forceinline
// setup helper for only the first three alike loops 23; both concrete group result types 23.
// Round 50 (lane 13, fast; aligned 4: the two zero stores and the model loop's copy): counter uninitialised with `for (i = 0`
// in the first loop 66; model animation without braces 23; model or text definition local 23; parent local for the model call
// 23; `if (!pane) return;` 23; model loop as a while 23; text test nested 23; text loop's own counter 23; counter before the
// pane lookup 25; screen pointer local in the model body or above its loop 23; animation type local 23, before the call 166.
// Round 121 (fast; aligned 17 throughout): one inner counter declared with i and reused for the text loop 23, the model loop 23, both
// 23; the old start_animation name for the model loop 23, the text loop 23, both 23; model declared apart from its assignment 23; declarations apart from assignments 23;
// pane != NULL with animating assigned apart 23; model loop as a while with its own reset 23.
// Round 51 (fast): `long i = 0;` above the pane lookup again 25 (text store `and`, model store still `and`); model loop's `if (!model) continue;` 23;
// own counters over the first, block-18, text and model loops in all 15 combinations 23-73; first loop resetting the counter with the zero above the if or above
// the call, `pane != NULL`, an extra `i = 0;` in the if 66 each; `long i;` above the lookup and `i = 0;` above the test 23; the model read through a base cast 23.
// Stores (block-18, text, model): counter zeroed above the if mov/mov/and, above the call mov/and/and, inside the if mov/mov/mov; retail mov/and/mov.
// Round 216 (m3 lane 3, fast): the model call and its animation read through one `c_class_1a2c81 *parent = screen;`
// (0x22fa5b takes the base pointer) 23 (same code: the EAX copy stays); the class's inline function_22e957 wrapper for
// the model loop's animation start 23; own text/model/both counters with the counter zeroed above the pane call 25/25/25,
// zeroed inside the if 66/66/66, above the if 23/23/23 (own counters never change the code). In retail the loops with a
// value0a store reset the offset with `mov` and the text loop (none) with `and`; ours swaps the text and model loops.
// Round 94 (lane 16, fast): text, model or block-18 element as pointer plus index 23/23/23; `bool const animating` 23;
// a const pane pointer 23.
// Round 73 (lane 14, fast): the text loop as `if (!text) continue;` then the animation test 23; that with the model loop
// as `if (!model) continue;` 23; the block-18 inner counter declared with i at the top 23; the model call through a base
// pointer declared in the loop 23; the text call assigned inside its test 23 (all the same code).
// Round 64 (m3 lane 2, fast): the text test as `animating && text` 26; the block-18 inner counter declared in its
// `for` 23; the model loop's start as `if (model && animating)` with the store under its own `if (model)` (0x22facd's
// shape) 23; the model pointer declared before its loop 23; a `*const` screen parameter 23 (all same code but the
// first); permuter (600 s, 55 tries) best 21 instructions, its baseline. The model loop's copy is the normal shape
// (matched 0x22facd copies the screen into ECX too); only retail's last loop reads [esi+0x34] directly.
// Round 85 (m3 lane 14, fast): the text helper 0x22f9bf taking a short index 23 (same code); the model helper 0x22fa5b as
// a member of the base widget (`this` the parent) 23, this function as a `__stdcall` member of the screen 23 (both same code,
// every caller still matches); one widget local shared by the five loops 23 (same code); the model loop's test as
// `pane->model_count > i` 23 (only the compare flips). Diagnostics: without the model loop's value0a store the model needs
// no callee-saved register and the screen is read as [esi+0x34] directly (54); one more loop after the model loop turns the
// model loop's reset into `mov` but keeps the EAX copy, so in our build the `and` comes from being the last loop and the copy
// from the model living in EDI.
// Round 86 (m3 lane 13, fast): the model loop in a force-inlined helper taking the screen, the pane and the flag 23
// (same code); `long i = 0;` above the pane lookup, re-measured, 25 (the text store becomes retail's `and`, the zero
// moves above the call, the model loop unchanged); an empty trailing loop over another pane block after the model
// loop 23 (deleted, same code); the text loop in such a helper 23, both loops in helpers 23 (same code). Diagnostics:
// without the second loop the stores stay mov/mov/and (text mov, model
// and), so the `and` follows the last loop, not a count of loops; the text loop placed after the model loop changes
// the whole allocation (screen kept in EBX). Reading: `and [slot], reg` is a constant-zero store whose immediate a late
// pass replaced by a zero register, `mov [slot], reg` a store the optimizer already tied to the counter; retail has
// the first in the text loop only.
// Round 157 (m3 lane 7, fast): the model loop walking a definition pointer (incremented in the call) 150 (421 bytes);
// the text loop walking one 46 (419 bytes); 0x22fa5b's parent parameter typed as the screen class, as 0x22f9bf's, 23 (same
// code). Stopped there: round 51's 15 counter combinations and round 86's diagnostics cover the counter and loop spellings.
// Round 122 (m3 lane 9, fast; control 23): 0-7 unused locals at the top 23 at every phase; the shared counter declared in the
// pane block after the flag 66; the model's animation start without braces 23; the text result typed as 0x22f9bf's return
// type 23. Diagnostic: the model's value0a store ahead of the animation start 11 at 414 bytes (the model stays in EAX, no
// EDI save or screen copy; the resets stay swapped), but retail stores after the call.
// Round 164 (m3 lane 7, fast): widgets and the flag given descriptive names 23, counters named index/child_index 23, the
// model result typed as the model widget (cast at the call) 23, the model animation start through the qualified base
// member 23 (all same code); the shared counter declared inside the pane block ahead of the flag 66.
// Round 166 (m3 lane 7, fast): one `long const &` to the screen's animation type read by all five loops 23; the screen as a
// base-widget parent pointer for the helper calls and every animation read 23; the model declared in its if condition 23;
// the text declared in its if condition with the animation test nested 23; both 23 (all the same code).
// Round 186 (m3 lane 6, fast): on `long i = 0;` above the pane lookup (25: the text reset becomes retail's `and`, the model
// reset stays `and` with the EAX copy): the model loop as a `while` 25, with `if (!model) continue;` 25, with `if (model &&
// animating)` and the store under its own `if (model)` 25, with its own counter declared in its `for` 25 or at the top 25 (all
// the same code); on main's body the text loop's own counter zeroed above the pane lookup 23 (same code).
// M3 lane 2 r90 (fast; all the same code): a `long const &` to the screen's animation type declared after the model call
// and read by the model's start 23, the same in the text loop 23; the model result as a `*const` local 23; the model
// definition as an `s_model_block &` element reference passed by address 23; the pane as a `*const &` bound to the getter's
// result 23. (The flag getter cannot take the screen without its cast: c_widget is not one of its bases.)
// M3 lane 13 r101 (fast): the definition moved to the end of the file (a prototype left in its place) 23; the implicit
// short conversion at all four value0a stores 23; the model's animation read through an explicit base-widget cast of the
// screen 23; all five animation starts through a forceinline (widget, screen) helper 23 (all the same code); `long i = 0;`
// above the pane call with `if (!pane) return;` 25 (the zero moves above the call). Permuter (seed 101, 600 s, fast,
// anneal): 76 tries, none below its reduced-image baseline 21 (full image 23).
// M3 lane 5 r193 (fast): a guard `if (pane->model_count > 0)` around the model loop 43 (422 bytes) and `if
// (pane->text_count > 0)` around the text loop 58 (418 bytes) (both emit their own test, nothing folds); the screen bound
// to a `c_class_1a2c81 &` before the model loop and used for its call and animation read 23; the model result as a
// `*const &` bound to the call 23; one widget local at function scope shared by the text and model loops 23 (all the
// same code). Retail's model loop alone reads `[esi + 0x34]` from the call's ESI; matched 0x22facd copies there too.
// M3 lane 12 r137 (fast; all the same code as main): a file-local inline accessor for the screen's animation type in the model
// loop 23, in the text loop 23, in all five loops 23; an inline value0a setter in the model loop 23, in the three value0a loops
// 23; accessor and setter together in the model loop 23; the model call and animation read through a `c_class_1473c9 *&`
// bound to the screen 23; the model bound to a `c_class_1a2c81 *&` over a plain local 23; `i = 0; if (i < count)` guarding the
// model loop 23, the text loop 23 (the guard folds away; it moves neither the resets nor the EAX copy).
// M3 lane 5 r198 (fast; control 23): the model loop on its own counter zeroed at its declaration with no reset in the
// `for`: declared at the function's top 150 (423 bytes), at the pane block's top 145, just before the text loop 74 (the
// counter then lives in memory across the earlier loops); `(short)i` at the text helper's call 53 (419 bytes); one widget
// pointer shared by the five loops and initialised NULL at the top 23; the flag declared false at the top, after or
// before the counter, and set in the pane block 23/23 (all three the same code). Diagnostics: a constant zero stored to
// a global after the model loop 31 (423 bytes: the model's reset stays `and`, the copy stays); the model loop deleted
// 131 (the text loop, then last, keeps `mov`); the model loop moved ahead of the text loop 158 (the model's reset is
// still the `and`), so in our build the `and` goes with the model loop wherever it stands, not with the last loop; a
// copy of the text loop after the model loop 108 and the text loop given a value0a store 57 (in both the model moves
// to ESI and the screen is reloaded from its home, no direct read); the model loop without its value0a store 54.
// Reading: `mov [slot], reg` is the zero shared with the counter's own register, `and [slot], reg` a literal zero the
// peephole pass rewrote; retail shares it in the model loop and not in the text loop.
// M3 lane 2 r99 (fast): `inline` on 0x22fa5b's definition 23 (stays out of line, same code); the model's value0a store
// written in both arms of the animation test 23; a separate widget local per loop declared at the pane block's top 23;
// `long i = 0;` above the pane lookup with the first loop also `for (i = 0;` 66, and the first loop `for (i = 0;` under
// main's `long i = 0;` 66 (both give one zero register, EBX, for the whole function; the model reset becomes `mov`).
// M3 lane 4 r214 (fast, with the file's 10 matched functions; aligned 4 / masked 3: the text and model resets
// swapped and the model loop's EAX copy of the screen): the flag as `char` 23; a `const` pane pointer 23; the text
// test as `text != NULL && animating` 23; the text loop's tests as `if (!text || !animating) continue;` 23; the text
// loop's counter reset as `i = 0;` ahead of `for (; ...)` 23; the same for the model loop 23 (all the same code).
// M3 lane 6 r197 (fast): `int i` 23 (same code); on the first loop's `for (i = 0;` under `long i = 0;` (66, re-measured): the
// text loop on its own `for (long t = 0;` counter 66, the model loop on its own 66, both 66 (every reset is then `mov` from
// the one zero register EBX, and the zero-register difference is not per loop).
// M3 lane 3 r266 (fast, control 23): the text loop's tests nested as `if (text) { if (animating) ... }` 23; the model
// call and its animation read through a `c_class_1a2c81 *parent = screen;` declared in the model loop's body 23; the
// text definition named before its call 23; the model definition named before its call 23; the text loop's animation
// read through an explicit base-widget cast 23 (all five the same code).
// M3 lane 4 r221 (fast, with the file's 10 matched functions): an `s_type_0cfb31 const &` to the screen's animation
// record read for the start in the model loop 23, in the text loop 23, in both 23; the text loop's start through the
// class's inline function_22e957 wrapper 23, both loops through it 23 (all the same code). Diagnostics: the text helper
// given a constant 0 for its index 47 (420 bytes: the text loop's counter moves to memory and the offset to ESI, the
// model loop unchanged, still `and` and the EAX copy); without the model's value0a store 54 (re-measured).
// M3 lane 2 r112 (fast with the file's 10 matched functions; control 23): `register long i` 23; the model's value0a
// through a `short index` named in its `if (model)` block 23; the model tests as `!= NULL` and `!= false` 23; the model
// loop as `i = 0; if (i < count) do ... while (++i < count);` 23 (all four the same code); the model loop walking a
// definition pointer stepped at the body's end 32 (412 B). Diagnostics: the text loop deleted (369 B) or without its
// animation start (395 B) moves the model to ESI and reloads the screen from its home, so the model loop's copy depends
// on the text loop. A compile-only build (no /GL) gives `and` resets in both loops and does not reproduce this function.
// M3 lane 8 r197 (fast with 0x22facd, 0x230427, 0x22f6ca): the screen parameter typed as the base widget (downcast for
// the pane getter and the two screen-typed helpers, the declaration in screen_widget_core.cpp changed to match) 23;
// the model definition as `pane->models + i` 23; the text and model loops stepping `++i` 23; the model's value0a
// store without the cast 23; the text call's definition as `pane->texts + i` 23 (all the same code). Compile-only (no
// LTCG conventions) gives both the text and model resets as `and` and reads the text loop's screen without a copy.
// M3 lane 3 r274 (fast, control 23): on main's body the text loop on its own counter declared in its `for` 23, the model
// loop so 23, both 23; the flag as `bool const` 23; a `continue;` closing the model loop's `if (model)` block 23 (all five
// the same code).
// M3 lane 3 r276 (fast with the file's 10 matched functions, control 23): the text loop on its own `int` counter 23; the
// model loop on its own `int` counter 23 (both the same code); `long i;` declared after the flag inside the pane block and
// zeroed by the first loop's `for (i = 0;` 66, that with the text loop's own `int` counter 66 (one zero register, EBX,
// for the whole function, every reset `mov`); `long i = 0;` above the pane call with the model loop on its own counter
// zeroed just ahead of it 25 (the text reset becomes retail's `and`, the model reset stays `and` with the EAX copy).
// M3 lane 6 r210 (fast): the model call given an explicit base-widget cast of the screen 23; the model loop as
// `if (!model) continue;` then the start and the store 23; the third loop's inner counter declared in its `for` 23; the
// text result typed as the text helper's return type 23, with the block-24 and block-18 results typed as theirs too 23
// (all the same code). Diagnostic: 1-8 unused initialised locals after `long i = 0;` 23 each (not a numbering effect).
// M3 lane 7 r199 (fast with 0x22facd/0x22fa5b, both MATCH): the model's animation type named in its animating block
// 23 (same code); the model's value0a store ahead of the start, re-measured, 11 at 414 B (the model then stays in EAX
// and is tested with `test eax, eax`; retail stores after the call); the model array named before its loop (`models =
// pane->models`) 38 (407 B), the text array so 41 (415 B), both 57 (406 B).
// M3 lane 16 r156 (fast with 0x22facd, 0x230427, 0x22f6ca; control 23): the text loop's test written
// `pane->text_count > i` 25 (check.py --fast agrees); the model's animation start reading the screen through a
// `c_class_1473c9 *const *` to the parameter 23 (same code, the EAX copy stays); a `continue;` after the model's value0a
// store 23 (same code). Diagnostics (not kept): the block-18 loop deleted 229 (327 B; the copy appears in the bitmap,
// block-24 and model loops), the bitmap loop deleted with the block-24 loop starting from the shared zero 194 (353 B; the
// model reset becomes `mov` as retail, but its EAX copy of the screen stays).
// M3 lane 5 r221 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the model loop's animation read through a
// `c_class_1473c9 *const &` bound to the screen ahead of the loop 23, the text loop's read so 23, both 23; the flag returned into
// a `started` local read through a `bool const &` 23; a screen copy declared ahead of the model loop for its call and read 23
// (all five the same code: the reference and the copy fold, the EAX copy and the swapped resets stay).
// M3 lane 3 r285 (h2m fast, control 23): a second named local `c_class_1a2c81 *parent = screen;` at the pane block's top
// used only for the model call 23; a `c_class_1473c9 *owner = screen;` used only for the text call 23; the model loop's
// flag test through a `bool const &` to the flag 23; a redundant `i = 0;` ahead of the model loop's `for (i = 0;` 23, ahead
// of the text loop's 23 (all five the same code).
// M3 lane 16 r159 (h2m fast; control 23): diagnostics on the model loop's EAX copy of the screen: the model's animation
// started without the flag test 25 (410 B; the copy stays though only the null test's branch separates the call from the
// push); the model started with no null test or flag test 139 (403 B; the push then reads `[esi + 0x34]` directly, as
// retail, so our build keeps the call's ESI only inside one block); the animation type read ahead of the model call 166
// (431 B); the same in the text loop 84 (431 B); a dead self-store of the text's value0a 23 (folded away).
// M3 lane 16 r161 (h2m fast with 0x22facd, 0x230427, 0x22f6ca, 0x22fa5b, all MATCH; control 23): the model's animation
// type named right after the model call, ahead of the null test, 23 (same code, the EAX copy stays); a `bool const` copy
// of the flag for the model loop 23 (same code); the model call and its animation read through a `c_class_1473c9 *const
// &` bound to the screen at the pane block's top 23 (same code); the text test written `animating && text` 26; the model
// start under `animating && model` with the index store under its own null test 32 (420 B).
// M3 lane 6 r220 (h2m fast with 0x22facd, 0x230427, 0x22f6ca, 0x22fa5b, all MATCH; control 23): the model loop on its own
// `short` counter stored to value0a without a cast 152 (421 B); the text loop on its own `short` counter 55; both 153 (421
// B); the shared counter typed `short` 112 (411 B); the model result as a `*const` local 23 (same code).
// M3 lane 13 r136 (h2m fast with 0x22facd/0x22fa5b, both MATCH; control 23): the parameter copied into a `screen` local at the
// top 23; the model loop's counter through a `long &` bound to i 23; the text loop's animation type through a `long const &` in
// its start block 23 (all three the same code); 0x22fa5b's definition parameter typed const does not compile (the model
// constructor takes a non-const block).
// M3 lane 15 r125 (h2m fast with 0x22facd, 0x22fa5b, 0x22f9bf, 0x22f6ca, all MATCH; control 23): diagnostic, the counter's
// zero above the pane lookup plus the model index stored ahead of its start 13 at 414 B (the text reset becomes `and`, but
// the model reset stays `and` and the model loop still copies the screen, `mov ecx, esi`, with the model in EAX, so the copy
// does not come from the model's EDI); the text loop nested like the others with the zero above the pane lookup 25; the zero
// above the pane lookup with the model loop on its own `for` counter 25; the model loop on its own counter with the shared
// counter uninitialised and zeroed by the first loop's `for (i = 0;` 66; only the shared counter zeroed that way 66.
// M3 lane 4 r243 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23 at 416 B): the text loop on its own
// counter declared and zeroed above the pane lookup 144 (421 B: that zero is live across the call), with the model loop
// on its own counter as well 168 (433 B), with the shared counter declared bare and zeroed by the first loop's `for (i =
// 0;` 155 (423 B); the text loop's own counter declared at the pane block's top 137 (421 B); the text loop's tests nested
// together with the model loop in 0x22facd's shape (`if (model && animating)` start, the store under its own `if
// (model)`) 23 (same code).
// M3 lane 1 r150 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the pane test as an early return
// (`if (!pane) return;`, and as `pane == NULL`) 23/23; the screen parameter declared `*const` 23; the model's animation
// type named inside its animating block 23; the model's `(short)i` named at the top of its `if (model)` block 23 (all five
// the same code: the swapped text/model zero stores and the model loop's EAX copy of the screen stay).
// M3 lane 6 r226 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text loop as a guarded do loop
// 23, the text and model loops both so 23; new trivial inline count accessors in the model loop's test, the text loop's
// test, both 23/23/23 (all five the same code).
// M3 lane 7 r213 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH; control 23; screened on a multi-object
// LTCG harness that reproduces this function exactly): 200 combinations of the counter scheme, early return, the
// `(short)` cast and nested or split guards in every loop give three codes only: main's; `long i = 0;` above the pane
// lookup (text reset retail's `and`, the zero rises above the call, the model loop keeps `and` and the screen copy) 25;
// a bare counter with `for (i = 0;` everywhere (every reset a `mov` from EBX). Forms: `long i;` in the pane block with
// `for (i = 0;` in every loop 66; `long i = 0;` in the pane block after the animating test 66; the model loop as `if
// (!model) continue;` 23; the model declared apart from its assignment 23; the model call or the type read through an
// explicit cast to the base type, both, or a qualified member: same code on the harness (the `mov eax, esi` copy stays).
// M3 lane 2 r137 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): on `long i = 0;` above the pane
// lookup (25): the model call and read through a base-typed local in the loop body 25; the model's null test as `if
// (!model) continue;` 25; the text tests nested 25; those two together 25; the base-typed local with the nested text
// tests 25 (all the 25 form's code). Retail has `and [frame slot], reg` in only four functions; in the matched ones it is
// a constant zero stored after a memset or compare left a zero register, so retail's text reset is a folded constant
// and its model reset a copy of the counter's register.
// M3 lane 14 r144 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH; control 23): the shared counter declared and
// zeroed at the pane block's top, ahead of the animating call 66; the model loop's test as `pane->model_count > i` 23 (same
// code); the text loop's test so 25, both 25; `long i = 0;` above the pane lookup with the model test swapped 25 (first
// +0xb). The matched sibling 0x22facd keeps a `mov ecx, esi` copy in its model loop, so the direct `[esi + 0x34]` read is
// particular to this loop.
// M3 lane 1 r157 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH each time; control 23). The screen's
// animation type read through a file-local inline accessor returning it as a one-long aggregate by value (the form that
// matched 0x151b80; such a copy is not merged with a plain read): in the model loop only 23, in the text loop only 23, in
// all five loops 23, in the text and model loops 23 (all four the same code as main); in the first four loops with the
// model loop plain 26 (417 B: the model takes ESI and the screen is reloaded from its home, as in the bitmap loop); in
// the bitmap loop only 160 (429 B, the shared zero moves to ESI); in the block-24 loop only 37 (415 B); in the block-18
// loop only 26 (417 B, the 26 code); in the first three loops 26. On `long i = 0;` above the pane lookup (25): plain 25
// re-measured, the accessor in the model loop 25, in the text loop 25 (same code each). The model loop's EAX copy and
// its `and` reset stay in every form whose model loop keeps the model in EDI.
// M3 lane 13 r145 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): one, two or three redundant
// parenthesis pairs around the model call's definition argument 23/23/23, around the text call's 23/23/23 (no phase
// effect on this integer code); 0x22fa5b returning the concrete model type, the model local typed so, 23; the text
// helper's index typed `short` with `(short)i` at the call 23 (same code); the pane declared in the `if` condition with
// `long i = 0;` above it 25 (the 25 form's code), with `long i = 0;` at the block's top 66. Diagnostic: the text loop
// without its flag test 46 (411 B; its reset stays `mov`, so the flag test does not set it).
// M3 lane 12 r179 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text loop's counter read through a
// `long &index = i;` bound in its body 23; the text and model loops both so 23 (both the same code); `long i = 0;` above
// the pane lookup with the text loop through that reference 25 (the 25 form's code); the block-18 inner counter declared
// `long j = 0;` 23 (same code); the pane test as an early `if (!pane) return;` with `long i = 0;` declared after it 66 (every
// reset then a `mov` from the one zero register).
// M3 lane 13 r150 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the model count read once into a
// `long` local for the model loop's test 156 (424 B), the text count so 62 (421 B), both 163 (429 B); the model array bound
// to a `s_model_block *const &` ahead of its loop 23, the text array so 23 (both the same code). All callees are matched.
// M3 lane 15 r140 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text loop's NULL test as
// `if (!text) continue;` then the animation test 23; its animation test outside the NULL test 26; the model loop's start
// and store in one `model && animating` arm with an `else if (model)` store 23; `s_screen_pane *const pane` 23; explicit
// `!= NULL` / `!= false` tests in the text and model loops 23 (the 23s the same code). Reading: matched /O1 0x2b3e4d's
// `and [slot], eax` is a plain `field = 0;` store to a memory local after a `repe cmpsd` left EAX zero, so retail's text
// reset is a constant-zero store given the zero register late, its model reset a store of the counter's zero register.
// M3 lane 6 r246 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23). Allocator reading: every loop's
// offset reset, counter zero, null test and flag test refers to one function-wide zero constant. In the last pass the
// bitmap, block-24, block-18 and text resets are register pieces of it (`mov [slot], reg`) and the model reset is its
// last use, a scratch zero (`and [slot], 0`, given EBX afterwards); retail has the text reset as the last use and the
// model reset as a piece. A forced-ranking search: the text reset forced to last use 22 (text `and`); the zero's range
// cut at the text loop's guard compare in its first split walk 21 (both resets retail's; only the model loop's EAX copy
// of the screen is left). That walk visits blocks breadth first with one shrinking set of free registers, and EBX is
// still free at the text guard in ours, so retail uses EBX up somewhere earlier in that walk. Forms, with that walk
// read: the text loop under `if (pane->text_count > 0)` 58 (418 B), the block-18 element read at each use 61 (417 B),
// `long i = 0;` above the pane lookup 25 (all three leave EBX free at the text guard); the text test written
// `pane->text_count > i` 25; diagnostic, a trailing loop over the list count after the model loop 53 (431 B, the
// model reset still the last use); a redundant `if (0 < pane->block_18_count)` around the block-18 loop 25, `if (0 <
// pane->block_24_count)` around the block-24 loop 25 (the walk unchanged: EBX still free at the text guard).
// Roasted-Codes (#1508 comment, 2026-11-26; fast reduced-image scores): `long i = 0;` above the pane lookup plus the model
// loop as a guarded do/while over an explicit zero-initialised byte offset 24 (416 B); both resets are retail's (text `and`,
// model `mov`) and the earlier loops keep retail's registers; left are the `xor ebx, ebx` ahead of the pane call and the
// model loop's `mov eax, esi`. Without the byte offset 25 (model reset back to `and`); with the zero after the lookup 69 (418 B).
// M3 lane 7 r232 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23). Allocator reading: in the model loop
// the screen parameter is one function-wide value with no register (its loop uses are the call's ESI load and the push
// base); the push's base is a scratch copy of ESI, where retail's push reads ESI itself. Forms: `bool const animating` 23;
// the model definition as `pane->models + i` 23; the text definition as `pane->texts + i` 23; the model loop's flag test
// as `animating == true` 24; the model's type read as `(*screen).animation.type` 23; the type named right after the
// model call (re-measured) 23.
// M3 lane 12 r194 (h2m fast with 0x22fa5b/0x22facd/0x22f9bf/0x22fa7d, all MATCH; control 23): the model helper's parent
// parameter typed as the screen (its only callers pass screens; 0x22fa5b and 0x22facd stay matched) 23; the text local
// typed as its helper's own return type 23; the block-24 and block-18 locals typed as their helpers' return types 23;
// one widget local declared at the pane block's top and reused by all five loops 23; the block-18 inner counter declared
// at the pane block's top 23 (all five the same code).
// M3 lane 15 r155 (h2m fast with the file's 10 matched functions; control 23): a forced-ranking search (priority, pick,
// cut and flag decisions, 120 of them) finds no match; the best is a forced split of the zero constant ahead of one use,
// 21. Tried: both definitions as pointer plus index 23 (same code); the screen's animation type read once into a named
// local for all five starts 134 (410 B); `long i = 0;` above the pane lookup with pointer-plus-index definitions 25; the
// block-18 element as `pane->blocks_18 + i` 23 (same code); every later loop's reset as `i = 0;` ahead of `for (;`,
// all four together, 23 (same code).
// M3 lane 15 r156 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23). Allocator reading: the model
// loop's screen pieces are never coloured, so the push base is a scratch copy of the call's ESI argument. Forms: `long i =
// 0;` above the pane lookup with the model's value0a store ahead of its start 13 (414 B); the store ahead with the model
// test written `pane->model_count > i` 13; the model loop on its own counter with the store ahead 11 (414 B: the store then
// sits before the start where retail stores after the call, so this family cannot match); `bool animating;` declared
// bare at function scope and assigned in the pane block 23 (same code); that with `long i = 0;` and the flag above the
// pane lookup 25. Body unchanged.
// M3 lane 4 r272 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23). Reading: the model loop's push base is
// a memory operand given the first dead register on a per-block cursor walked backward (EAX, the model being in EDI), and
// the later forwarding makes it the `mov eax, esi` copy; the text loop's push finds EAX live and takes ECX in both builds.
// Forms: the block-18 element pointer declared once ahead of its loop 23; the block-18 inner counter zeroed at its
// declaration 23 (both the same code); the flag as `function_22f0ff(...) != false` 141 (419 B).
// M3 lane 2 r164 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23). Allocator view: every block weighs
// 1 here, and the screen's model-loop pieces stay uncoloured (weighted cost <= 0); matched 0x22facd keeps the copy (`mov
// ecx, esi`) in its model loop, where the model stays in EAX. Forms: the text loop's null test as `if (!text) continue;`
// 23; the model loop's as `if (!model) continue;` 23; that with `long i = 0;` above the pane lookup 25; both loops with
// `continue` 23; the text and model loops each on their own for-scoped counter, both at once, 23 (the 23s the same code).
// All restored.
// M3 lane 14 r169 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text count read once into a
// `long text_count` ahead of its loop 62 (421 B); the model count so 156 (424 B); both 163 (429 B); on `long i = 0;` above
// the pane lookup (25) the model count local 42 (422 B), both count locals 71 (427 B). All restored.
// M3 lane 15 r161 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): redundant count guards (no code of
// their own) around the model loop 70 (419 B), around the bitmap loop 23 (same code), around both 70 (419 B), around the
// block-18 inner loop 91 (421 B); the model guard with `long i = 0;` above the pane lookup 25 (the 25 form's code). A
// forced-ranking search of 40 decisions found nothing below 23. Restored.
// M3 lane 12 r204 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the bitmap loop's null test as
// `if (!bitmap) continue;` 23; the block-24 loop's so 23; the block-18 inner loop's so 23; all three together 23; the
// block-18 element bound as an `s_widget_block_18 &` passed by address 23 (all five the same code). All restored.
// M3 lane 8 r254 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the flag as `byte` 23 (same code), as
// `long` 140 (419 B); the counter's `long i = 0;` moved into the pane block after the flag 66, ahead of the flag 66; the
// byte flag with the model loop's test written `animating == true` 24. Body unchanged.
// M3 lane 1 r187 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text result declared in its
// `if` condition with the flag test nested 23; that with the model result declared in its condition too 23; an explicit
// `return;` closing the body 23; the model's start reading `(*screen).animation.type` 23; the block-18 loop's counter
// reset as `i = 0;` ahead of `for (; ...)` 23 (all five the same code). A forced-ranking search (40 builds: pane, model
// and text ranks and picks, cuts, flags) found nothing below 23: the swapped resets are peephole forms, not colouring.
// Body unchanged.
// M3 lane 2 r171 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): an empty `do {} while (false);`
// join marker after each of the body's 35 statements and closing braces, one at a time, 23 each (same code); the marker
// as an else arm of the model's null test 23, of the model's flag test 23, of the text test 23 (same code), of the pane
// test 30; the text and model elements through a file-local inline element accessor (a template, by index) 32 (413 B: it
// stays out of line under /O1). Body unchanged.
// An optional animated screen 139, animation record 152, or animation-type pointer 152; the active record
// returned by a query 159. Selecting the recipient at each creation 148. Starting each child from the
// optional record 152, forced inline 152, from the optional screen 139. Separate inlined creation loops
// for texts 23, models 23, both independently 23, or both together with a common index 23.
// Animation from the attached parent for models 24, texts and models 32, every child 35. A child-returning
// animation step for models 46, all factories 188, both final factories 79. All attached parents through
// that step 172, forced inline 35. A whole creation pass specialized on animation activity 520.
// The model's parent load replaces the extra screen copy, but still needs a separate pointer load.
// Ordinal from the retained model/bitmap/group/grid definition 180/177/129/107, all four 245. Looking up
// the owning screen for model animation 29, text 53, every child 153. Text ordinal from its selected tag
// element 72. Consuming the ordinal at definition fetch for text/model/both 59/41/70, all five passes 208.
// Retaining the model ordinal field address across animation scored 23, a nullable field
// destination 78, and independent animation and publication tests 43. Across all indexed child
// kinds, the field address and nullable destination scored 23/191. Splitting active from inactive
// texts or models scored 97/108, also 97/108 with a retained model ordinal address. Both 23s keep
// the reversed offset resets and the extra screen copy.
// M3 lane 8 r260 (fast screen with 0x22facd, MATCH each run; control 23): the model loop on its own `unsigned long` counter
// 23 (the compares become `jbe`/`jb`, the reset stays `and` and the EAX copy stays); the text loop so 25; both 25; `long i
// = 0;` above the pane lookup with the unsigned model counter 25 (model reset still `and`); the block-18 inner counter
// `unsigned long` 25. Allocator view: the model loop's screen piece has priority 4 in the first pass (+10 over its three
// referencing blocks, -6 over three blocks it lives through) and later stays uncoloured. Body unchanged.
// Checked pane elements for models, texts, both or all five lists scored 163/61/73/170.
// Advancing the ordinal in the element query scored 147/45/67/146. Selecting the text,
// model or both tables in the loop condition scored 65/34/65, and selecting their pane
// 60. Carrying the admitted screen for models or both passes scored 30/57,
// the model pane alone 26. Selecting the model table recovered the direct animation push
// and MOV reset, but introduced a table-pointer test and changed the loop back edge.
// M3 lane 3 r336 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the pane assigned inside its test
// (`if ((pane = screen->get_current_pane()) != NULL)`) 25 (first difference +0xb); one `s_type_0cfb31 const *` to the
// screen's animation record read by all five starts 23 (same code), that with `long i = 0;` above the pane lookup 25;
// the block-18 inner loop bounded by a `long count` read once 89 (420 B); every loop test written count first
// (`pane->..._count > i`) 33. All restored.
// The text and model offset resets are reversed and model animation still copies the screen. Skip
// failed models 74, skip failed texts 78, skip failures in both final lists 117, skip failed grid
// children 92, skip failures in all lists 282, pending model 47, pending text 61, pending text and
// model 74, pending grid child 87, pending child in all lists 167.
// The model, text, or both live count fields as loop bounds scored 23/23/23. The model table field scored
// 23, live count and table fields for models, both final passes, or all lists 23/23/23. Carrying the
// attached parent through models, bitmaps, or both scored 31/165/168. The model parent carried only to
// the next factory scored 35. The model carry pushes the animation directly from ESI but reloads ESI from
// the child.
// M3 lane 16 r219 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the text loop under `if
// (pane->text_count > 0)` together with `if (pane->model_count <= 0) return;` ahead of the model loop 67 (424 B); that
// early return alone 43 (422 B); the text count, the model count each read through a `long const &` bound ahead of its
// loop 23/23 (same code). Diagnostics, restored: the text loop given a value0a store like the other loops 57 (424 B); the
// text loop's animation start removed 63 (395 B); neither moves the text reset to `and` or the model reset to `mov`. The
// allocator's cost pass gives the text and model preheaders the same code (the offset assigned the function-wide zero),
// so the swap is made after colouring. Body unchanged.
// A before-first ordinal advanced at the live count test scored 23 for models, texts, both,
// grid children, grids with children, or both grouped lists. Bitmaps alone or every list
// scored 66: model animation pushes from ESI, but the preceding lists share EBX for zero.
// Using the appended model for animation and its ordinal scored 42, for animation alone 83,
// using the appended bitmap and model for both 192. Before-first final lists with the
// appended model for animation scored 83. The appended-child lookup adds a sibling walk.
// M3 lane 6 r276 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca/0x230427, all MATCH; control 23): the screen parameter
// as a `c_class_1473c9 &` at the definition, the declaration and both calls 23; the pane bound to an `s_screen_pane &`
// after its null test and read by every loop 23; the text loop in a `{}` block of its own with its widget declared at the
// block's top 23; file-local `__forceinline` model and text element accessors taking (pane, index) 23 (all four the same
// code); the reference parameter with `long i = 0;` above the pane lookup 25 (the 25 code). Allocator ledger: the screen
// is one function-wide value (priority 2 in the first pass); its model-loop piece is referenced in the call block
// (cost 1) and the start block (cost 3), lives unreferenced through the flag, store and latch blocks and is never
// given a register. Body unchanged.
// The text and model offset resets are still reversed, and model animation still copies the screen.
// Using NONE for the ordinal of an empty or exhausted list scored 159 for models, 69 for texts, 77
// for both, 107 for grid children, 121 for grids and children, 142 for block-24 widgets, 162 for
// bitmaps, 212 for all lists before text and 235 for every list. Recovering the attached model
// through its predecessor or the first-child link scored 87 for animation, 182 for ordinal
// publication, 84 for both. Text animation scored 71, both final animations 113, text animation and
// both model operations 110, all indexed publications 258 and all animations 297. The model animation
// and combined model forms recovered the MOV reset and ESI push but added a sibling-link selection.
// M3 lane 7 r262 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): all five loops' null tests as `if
// (!widget) continue;` at once 23; all five loops as `while` loops reset and stepped by hand 23 (both the same code); the
// flag as `function_22f0ff(...) ? true : false` 141 (419 B); no shared counter, all five loops on their own `for (long i =
// 0;` counters 73; the text loop's tests nested flag first 26. Body unchanged.
// Carrying the previous text's parent or the text itself to model creation and animation
// scored 71/75. Carrying the parent's animation record, or the last animated text's parent
// or widget for model animation scored 82/72/87. Including grid attachments before the text
// pass scored 122/128/133/116/140 in the same order. The two carried-child factory forms
// push the type directly from ESI but add a parent selection before the model loop.
// M3 lane 13 r190 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the model local `*const` 23; the
// model loop on its own `short` counter stored straight to value0a 152 (421 B); the model's value0a store written in
// both arms of the flag test 23 (tail-merged, same code); the text loop's tests nested flag first 26; the text loop's
// call and type read through a parent pointer named ahead of the loop 23. Allocator reading: the screen's three loop pieces stay
// uncoloured (weighted cost <= 0), so the model loop's push base is a scratch copy. All restored.
// The text/model offset clears are reversed and the model animation still copies the screen.
// Computing ordinals from the factory input and its captured table base scored 180 for
// models, 106 for grids, 130 for groups, 180 for bitmaps and 248 for all four.
// Taking the vacant link before model creation scored 202 for animation, 201 for the
// ordinal and 201 for both. Texts by that link scored 108. Carrying the link between
// allocations scored 102 for models and 120 for texts.
// One byte cursor with the ordinal recovered for models, texts, both, grids, groups,
// bitmaps or every list scored 84/68/98/100/134/157/217. Using a signed wide byte
// extent for models, texts or both scored 244/234/326. Resolving the model's insertion
// ordinal before or after creation scored 188/91, for animation alone 54/48, for
// numbering alone 191. Resolving both bitmaps and models scored 203. The final push
// uses ESI but the child lookup remains. The offset clears are still exchanged.
// A closed last ordinal for models, texts, both, grid cells, grids with their cells, groups,
// bitmaps or all lists scored 37/68/75/86/103/124/160/205. The model alone gives the MOV
// reset and direct ESI animation push, with extra branches for the empty interval. A wide
// last ordinal for models, texts or both scored 92/114/170, a wide remaining count
// 54/68/99 and a wide required count for models or texts 57/75. Reading the pane-selection
// delegate's owner for model animation scored 171. Using it for creation and animation of
// models, texts, both or all children scored 33/43/146/182. The model adds an owner load.
// M3 lane 5 r287 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23), pairs of forms that gave
// the same code alone: a const pane pointer with a const flag 23; the model and the text declared in their if conditions
// (text animation nested) 23; the counter zeroed above the pane lookup with the text loop's `if (!text) continue;` 25;
// every definition as pointer plus index 23; the flag and the zeroed counter both above the pane lookup 31. No lower score.
// Typed pane cursors for text and model or all lists scored 150/151. Live range views scored
// 177/236. Explicit inline requests gave the same four scores. Consuming the ordinal at
// model publication, text dispatch or both scored 24/36/34, or 159 for all three single-child
// publications with or without text dispatch. Resetting the cursor on exhaustion across the last
// two, last three or all five lists scored 55/115/170. Nonnegative unsigned sizes for models,
// both final lists or all lists scored 30/60/168. Signed sizes for models or both scored 30/60.
// M3 lane 2 r208 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23): redundant `if (0 < count)`
// guards around all five loops at once 71 (420 B); around the bitmap, block-24 and block-18 loops 27 (416 B: each
// guard only moves its counter's zero store below the `jle`, the text/model resets and the EAX copy stay); around the
// block-24 and text loops 28 (417 B); those three guards with `long i = 0;` above the pane lookup 29 (first +0xb);
// `register` on the pane 23 (same code); re-measured, `long i;` after the flag with `for (i = 0;` in the first loop and
// the text loop on its own counter 66. A three-deep forced-ranking search (40 builds, single decisions only within its
// budget) found nothing below 23. Body unchanged.
// A live suffix length scored 37/72/195. A checked traversal yielding the model ordinal or
// both final ordinals scored 152/51. Normalizing model count gives the MOV and direct ESI push
// at 414 bytes, but moves the clear before the count test and adds a branch to the back edge.
// M3 lane 15 r190 (fast screen with 0x22facd/0x22fa5b/0x22f9bf/0x230427/0x22f6ca, all MATCH; control 23). Allocator
// reading: the function-wide zero is kept to the byte registers by its byte-wide uses (the five flag tests and the
// inner loop's count guard; with both made dword-wide, a diagnostic, it may take ESI or EDI). Its range is cut where
// a walk over the blocks runs out of registers. Ours reaches the text and the model guards holding only EBX, so the
// model counter's EBX takes the zero's last register there: the cut falls after the counter's `xor`, the model
// preheader's piece keeps two references (the compare and the reset) and is not coloured (`and`), while the text
// counter's ESI costs the zero nothing (three references, coloured with the counter: `mov`). Retail is the mirror
// image, as if the zero reached the text guard holding only ESI. Diagnostics (not keepable): the flag as a dword
// with the inner count read as a dword 139 (418 B: the model reset becomes retail's `mov`, the text preheader gets
// a second `xor`, the EAX copy stays); the dword inner count alone 35 (413 B). Forms: no `__stdcall` on the
// definition and its declaration 23 (the link passes the screen on the stack by itself, same code); the inner guard
// as `j < (long)block->count` 23 (same code), as `block->count > j` 25; no `__stdcall` with `long i = 0;` above the
// pane lookup 25; no `__stdcall` with the pane test as an early return 23 (same code). Body unchanged.
// M3 lane 5 r289 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23). The zero's first split
// walk goes breadth first from the pane test with one shrinking set of free registers (EBX alone after the first two
// calls) and is cut only inside the block-24 and text bodies, where EBX is loaded as a call's register argument; so
// loop shapes that might put a body block ahead of the next guard in that order, each as `i = 0; if (i < count) do
// ... while (++i < count);`: the text loop 23; the block-24 loop 23; the bitmap loop (no reset) 23; the text and model
// loops together 23; the block-18 inner loop on `long j = 0;` 23 (all five the same code as the body: the front end
// already rotates each `for`). Body unchanged.
// M3 lane 15 r191 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23). Allocator ledger: the
// text counter ranks 15 and takes ESI, the model counter 10 and takes EBX, both in the first pass; the zero ranks -14
// there and is split later, and the screen's two references in the model loop (call block and start block) never
// form a piece of their own, so the `mov eax, esi` copy is a scratch temporary. Forms: `text` and `model` declared
// bare at the function's top, ahead of the pane lookup 23; `bool animating;` declared bare there and assigned in the
// pane block 23; `long j;` declared there 23; every local declared bare at the top and assigned in order 23 (all the
// same code); the text test written `pane->text_count > i` re-measured 25 (only the latch compare flips); the text
// array read into a `texts` local inside the loop body, ahead of the call 51 (422 B); the model array read into a
// `models` local inside the loop body 77 (425 B). Body unchanged.
// M3 lane 14 r199 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): the block-18 loop with no
// element local, `pane->blocks_18[i]` read at the inner test and the call, 61 (417 B); the bitmap count read once into a
// `long` ahead of its loop 158 (427 B); the block-24 count so 120 (421 B); the block-18 outer count so 96 (421 B); the
// flag as `!!function_22f0ff(...)` 141 (419 B, as the listed `!= false`). Re-measured (listed above): the text tests as
// `if (!text) continue;` 23, nested 23; the model's as `continue` 23; the inner counter in its `for` 23; the model
// test as `pane->model_count > i` 23, the inner test as `block->count > j` 25; the counter bare in the pane block after
// the flag 66; the bitmap loop's `for (i = 0;` 66; the flag a `long` 140. Body unchanged.
// M3 lane 2 r194 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23): every combination of the five loops
// on their own for-scoped counters against the shared `i` (31 forms): any set with the bitmap loop's own counter 66 or 73,
// with the block-24 or block-18 loop's own counter 31, with only the text and/or model loop's own 23 (same code); the
// screen parameter `*const` 23; the text, the model or both starts through the widget's inline old-name wrapper of
// start_animation 23/23/23; the model's start reading the type through a `const &` bound to the screen's animation
// record 23 (all the same code). Body unchanged.
// M3 lane 7 r273 (fast screen with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH; control 23): a forced-ranking search over
// thirty single allocator decisions (pane and model ranks, cuts, reload flags, register picks) finds no match. Forms: the
// text test as `animating && text` 26; the model element as `pane->models + i` 23 (same code); a named copy of the screen
// ahead of the model loop for its call and its animation 23, inside the model's animation arm only 23 (both propagated,
// same code); the model's value0a store ahead of its animation start 11 (414 B, not kept: retail stores it after the call;
// ours then keeps the model in EAX, the direct ESI push appears, and the two offset resets stay swapped). Body unchanged.
// M3 lane 5 r295 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH; control 23 at 416 B): a forced-ranking search
// two decisions deep finds no match. On the store-first model form (11, 414 B, retail stores after the call): the text
// test nested 11; the text result typed as 0x22f9bf's return type 11; `long i = 0;` above the pane lookup 13 (414 B).
// The model helper's screen cast to the base widget 23 (same code); the model result declared ahead of its loop 23; the
// model definition local 23; `animating && text` 26. Body unchanged.
// M3 lane 8 r283 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23): the pane declared in
// the `if` condition, with `long i = 0;` above it 25 (the listed counter-above-the-lookup code), as the block's first
// statement 66, after the flag 66; the model's index store as `(short)(i & 0xffff)` 23; the flag getter's widget
// through a named `c_widget *` 23 (both the same code). Body unchanged.
// M3 lane 11 r215 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23). Allocator view: in the
// model loop the screen is read at the call (its ESI argument, cost 1) and at the push (cost 3), but those two uses only
// sit in pieces that span the whole function and are not worth a register, so the push reads a scratch copy. Forms: a
// redundant `if (0 < pane->model_count)` around the model loop 70 (419 B, the copy stays); that guard with one around
// the text loop too 71 (420 B); the model count read once into a `long` ahead of its loop 156 (424 B); the text count so
// 62 (421 B); both 163 (429 B). Body unchanged.
// M3 lane 4 r315 (fast screen with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca/0x230427, all MATCH each run; control 23): the
// text loop's tests as `if (!text || !animating) continue;` 23; the model's start under `if (model && animating)` with
// its value0a store under a second `if (model)` 23; a new file-local inline helper starting a child's animation when the
// flag is set, called by the bitmap, block-24, text and model loops, 23 (all three the same code); a new file-local helper
// for the whole null-test, start and value0a step, called by the four numbered loops, plain `inline` 185 (355 B: kept out
// of line), `__forceinline` 23 (same code). Body unchanged.
// M3 lane 8 r288 (fast screen with 0x22facd/0x22fa5b, both MATCH; control 23). Reading: the memory-operand pass that
// gives our `mov eax, esi` picks the first dead register in the order EAX, ECX, EDX, ESI, and EDX is dead at the model
// loop's push in both builds, so retail's direct `[esi + 0x34]` read is a coloured register piece of the screen in that
// loop, not that pass. Forms: the model start as a conditional expression statement 23; the start and the store under
// two separate `if (model)` tests 23; the model assigned inside its test 23 (the three the same code); all five flag
// tests as `animating == true` 32; the block-18 inner counter declared in its `for` with `++j` 23. Body unchanged.
// M3 lane 1 r223 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B: the text and
// model offset resets swapped, `mov` against retail's `and` and the reverse, and the model loop's EAX copy of the
// screen). The element offset written out as a `long offset` local of the pane block, stepped in the `for`: in the
// model loop, `for (i = 0, offset = 0; ...; i++, offset += sizeof(...))` 24 (416 B: the model reset stays `and` and
// moves ahead of the guard's branch, the text reset stays `mov`); in the text loop 27 (417 B: its `mov` moves ahead
// of the guard's branch and the model loop reloads the screen from its home); in both, sharing the local, 31
// (417 B); the model loop with the offset reset first, `for (offset = 0, i = 0;` 69 (419 B); the text loop so 27
// (the comma order changes nothing there). The element as a byte sum on the index with no offset local,
// `(byte *)pane->models + i * sizeof(...)` with the text element as `pane->texts + i` 23, the text element as that
// byte sum 23 (both the same code: the product is reduced to the same hidden offset). Body unchanged.
// M3 lane 13 r212 (fast screen with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH each run; control 23 at 416 B).
// Allocator view of the two resets: at the text loop's entry the zero constant's piece holds three uses (the counter's
// reset, the guard and the offset's reset) and is coloured with the counter's register, which gives the `mov`; at the
// model loop's entry the guard and the reset sit in a two-use piece that is not worth a register (the model loop's
// hidden offset is still a candidate there, so its reset costs nothing), which gives the `and`; retail has the two the
// other way round. Forms: the text guard as `pane->text_count > i` 25; the text loop as `i = 0; if (pane->text_count >
// 0) do { } while (++i < pane->text_count);` 23, the model loop so 23 (same code each); the text loop on its own `long
// text_index = 0;` declared beside the flag 134 (421 B), the model loop on such a counter 145 (423 B), both 155
// (430 B); the model's create-and-start step through a new file-local forceinline helper taking the screen, the
// definition and the flag 23, that helper shared with 0x22facd's model loop 23, the text loop's body through a like
// helper 23, both helpers 23 (same code each). Body unchanged.
// M3 lane 16 r250 (fast screen with 0x22facd/0x22f6ca/0x22fa7d, all MATCH each run; control 23 at 416 B): the shared
// counter `short` 112 (411 B); the block-18 inner counter `short` 86 (420 B); the block-18 element bound as a reference,
// its count read and the helper's argument through it, 23 (same code); the block-24 definition bound as a reference ahead
// of its helper call 37 (415 B: that loop then keeps the screen in ESI and pushes the animation type through the same
// EAX copy); the model definition bound as a reference ahead of its helper call 23 (same code). Body unchanged.
// M3 lane 4 r320 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the screen bound
// by a `*const &` inside the model's animation arm 23; the model's tests written `model != NULL` and `animating !=
// false` 23; the animation type read into a `long` after the model test 23, right after the model call 23 (both sunk
// into the arm); the text loop's animation type named inside its arm 23 (all five the same code). Body unchanged.
// M3 lane 1 r226 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B).
// Allocator view on main: the model loop's counter (EBX) and model (EDI) are coloured in the first pass, while every
// screen piece through the model loop stays uncoloured (weighted cost <= 0), so its push reads the EAX copy. Forms: the
// model loop in a new file-local forceinline routine taking the screen, the pane and the flag, with its own counter, 23;
// the text and model loops each in such a routine 23; the model routine taking the screen as the base widget (its call
// and the animation type through that pointer) 23; the screen passed to the model helper through an explicit base cast
// 23; the pane test written `pane != NULL` 23 (all the same code). Body unchanged.
// M3 lane 14 r213 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B).
// Allocator view, added to the r212 one: the zero constant is one candidate for the whole function (28 references)
// that fails and is cut at every loop entry. The text entry's piece is ranked in the last pass, after the text offset
// has gone to its frame home, so the reset counts (guard block 3 + reset block 1 = 4, three references) and it takes
// the counter's ESI; the model entry's piece is ranked four passes earlier, while the model offset's own piece (reset
// and element, 5) is still a candidate, so its reset block counts nothing (4, two references) and it ends without a
// register. Forms: one `c_class_1a2c81 *child` declared after the flag and assigned in all five loops 23; that
// pointer shared by the four index-storing loops with the text keeping its own 23; one pointer declared ahead of the
// text loop and shared by the text and model loops 23; the text loop's index copied into a `long text_index` used for
// the argument and the element 23; the model's index narrowed into a named `short` ahead of its helper call 23 (all
// five the same code). Body unchanged.
// M3 lane 1 r227 (reduced-image screen with 0x22facd, MATCH each run; control 23): the shared counter declared and
// zeroed after the `animating` call inside the pane test 66; the text loop's body as `if (!text || !animating) continue;`
// then the start 23 (same code); the model loop's test written `pane->model_count > i` 23 (same code); the text loop's
// test written `pane->text_count > i` 25; the text block array read into a loop-body local and indexed 51 (422 B).
// A forced-ranking search over 40 builds found nothing below 23. Body unchanged.
// M3 lane 4 r322 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B). Retail's
// matched 0x22facd copies the screen before its model loop's push (`mov ecx, esi`) because its model result stays in
// EAX; here the model result moves to EDI and retail pushes through ESI with no copy, so retail's screen value is one
// value across the model call. Forms: the pane pointer `*const` 23; the flag `bool const` 23; the model's animation
// type read through the base widget cast 23; the text or the model counter zeroed in its own statement ahead of a
// `for (; ...)` 23 / 23 (all five the same code). Body unchanged.
// M3 lane 3 r371 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B).
// Reading: retail's text loop has both of its pieces uncoloured (the `and` reset, the ECX copy of the screen) and its
// model loop both coloured (the `mov` reset from EBX, the push through ESI); ours colours the text loop's zero piece
// and neither of the model loop's. Forms: the flag as `function_22f0ff(...) != false` 141 (419 B); the text test
// written `animating && text` 26; the model body as `if (!model) continue;` with unbraced arms 23 (the listed
// continue form's code); the flag declared false beside the counter and assigned in the pane block 23; the text body
// as `if (!text) continue;` then the flag test 23 (the 23s the same code). Body unchanged.
// M3 lane 3 r372 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the
// text test written `text != NULL && animating` 23; the screen parameter `*const` 23; the flag declared bare beside the
// counter and assigned in the pane block 23; the model result declared bare ahead of its loop and assigned in it 23
// (the four the same code); the model's index store ahead of its animation start 11 (414 B; not retail's order, which
// stores after the call: the model then stays in EAX, the screen copy and both resets are unchanged). Body unchanged.
// Then: the model's start split into `model && animating` ahead of a separate `if (model)` store 23; the nested start
// with the store in its own `if (model)` 23; the store without its `(short)` cast 23; the model test written
// `model != 0` 23; the block-24 loop's start split as the first 23 (the five the same code as main). Body unchanged.
// M3 lane 2 r215 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf/0x22f6ca, all MATCH each run; control 23 at
// 416 B). The zero's first split walk re-read: each call or register-argument load it meets takes one register from
// its free set (EAX and ECX at the flag call, EDX at the bitmap body's call), so it reaches the text guard holding
// EBX and is cut only inside the block-24 and text bodies; nothing ahead of the text guard in that walk loads EBX.
// Forms: the flag typed `char` 23; every flag test written `animating != false` 23; the text body as a nested
// `if (text) { if (animating) ... }` with a compiled-out-statement marker (`do {} while (false);`) after the inner
// test 23; that marker between the model's start and its index store 23; the model loop reading the pane through
// its own pointer local declared ahead of the loop 23 (the five the same code). Body unchanged.
// M3 lane 12 r250 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B):
// the pane declared in the `if` condition with the counter declared bare in the pane block and each loop zeroing it 66
// (416 B), that with `long i = 0;` declared first in the pane block 66 (the zero moves under the pane test, as listed);
// the pane pointer to const 23; `register long i = 0;` 23; the model and text elements as `pane->models + i` and
// `pane->texts + i` 23 (the three the same code). Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B; aligned
// difference still the text reset, the model reset and the model loop's EAX copy of the screen). Forms: the block-18
// inner counter typed `char` like the count it runs to 91 (417 B); the model definition as a pointer stepped beside the
// counter (`definition++` in the `for`) 33 (412 B: the offset slot then holds the pointer, the model result moves to
// ESI and the screen is read from its home); the model declared in its `if` condition 23; the text declared in its `if`
// condition with the flag tested in a nested `if` 23 (both the same code); the block-18 element as a pointer stepped
// beside the counter 136 (412 B). Body unchanged.
// M3 lane 16 r258 (reduced-image screen with 0x22facd, MATCH each run; control 23 at 416 B). Allocator view: the
// screen's pieces in the text and model loops are all left uncoloured (weighted cost <= 0), so the model loop's push
// base is a scratch copy of ESI where retail's piece holds ESI; a forced-ranking search over 16 builds found nothing
// below 23. Forms: the text array read into a local ahead of its loop and indexed 41 (415 B); the model array
// likewise 38 (407 B); one shared widget result variable for all five loops 23 (same code); the text test written
// `text != NULL && animating != false` 23 (same code); `long i = 0;` ahead of the pane declared in the `if`
// condition 25; the listed split model start re-measured 23. Body unchanged.
// M3 lane 5 r316 (reduced-image screen with 0x22facd, 0x22fa5b and 0x22f9bf, all MATCH each run; control 23 at 416 B):
// the pane pointer `*const` 23; the block-18 element bound as a reference (`block.count`, `&block` at the call) 23; a
// redundant `if (0 < block->count)` around the block-18 inner loop 91 (421 B: the guard keeps its own compare); a
// redundant `if (0 < pane->bitmap_count)` around the bitmap loop 23 (folds; the same code); both guards 91 (421 B).
// Body unchanged.
// M3 lane 1 r236 (reduced-image screen with 0x22facd, MATCH each run; control 23 at 416 B): the three index stores cast
// `(word)i` 23 (same code); the text body as `if (!text || !animating) continue;` with every other loop's body in the
// same `continue` form 23 (same code); the model loop's result named `widget` as in the bitmap and block loops 23,
// every loop's result so 23; the model loop's bound read once into a `long model_count` ahead of its `for` 156 (424 B).
// Re-measured: the text test nested flag first 26; the text and model bodies in the `continue` form 23, with the model
// loop on its own `for` counter 23. Body unchanged.
// M3 lane 15 r219 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf/0x22fa30/0x22fa7d, all MATCH each run;
// control 23 at 416 B), aimed at the symbol order the helpers' definitions set: the model helper 0x22fa5b defined
// below this function (its prototype left in its place) 23; the text helper 0x22f9bf so 23; both 23; the bitmap
// helper 0x22fa30 so 23; 0x22fa7d so 23 (all five the same code). Body unchanged.
// Selecting an animation source per creation in the model loop vs both text and model loops,
// the optional parent/record after success scored 32/57 and 38/69, across the factory 196/209 and
// 202/208. Selecting the parent/record by the returned child to guard completion scored
// 72/78 and 175/193. The conditional parent after success adds neg/sbb and a mask.
// The record across both factories also takes 0x22f6ca to 7 and 0x230427 to 3.
// M3 lane 13 r227 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf/0x22fa30/0x22fa7d, all MATCH each run; control
// 23 at 416 B). Every loop's element address through one file-local inline element routine (elements, index), with
// the element held in a local inside 127 (410 B), returning the address directly 127 (410 B: both lose the hidden
// element offsets the five loops step); the block-18 inner counter declared at the top beside `i` 23 (same code); a
// redundant `if (0 < pane->text_count)` around the text loop 26 (417 B); that guard together with the listed one
// around the model loop 71 (420 B). Body unchanged.
// M3 lane 15 r221 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf/0x22fa30/0x22fa7d, all MATCH each run; control
// 23 at 416 B). Element pointers stepped in the `for` beside the counter: the text loop's alone 44 (416 B: the element
// is then loaded ahead of the guard and kept in the offset's frame cell); the text and model loops' 52 (411 B); the
// bitmap loop's 148 (421 B, first +0x9); the bitmap and text loops' 139 (423 B). `long i = 0;` above the pane lookup
// with the pane test as an early return 25 (the listed counter-above-the-lookup code). Body unchanged.
// M3 lane 3 r381 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the
// text and model loops stepped `i += 1` 23; the shared counter typed `int` 23; every loop, the block-18 inner one too,
// pre-incremented 23; the flag as `function_22f0ff(...) ? true : false` 141 (419 B, the `!= false` code); the model
// loop's flag test alone written `animating != false` 23 (the 23s the same code). Re-measured: the model definition
// local 23; the text test nested 23; a screen copy declared in the model body for the call and the read 23. Body
// unchanged.
// M3 lane 8 r310 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23). Ranking: the
// model loop's screen piece ranks 4 in the first pass (+10 over three referencing blocks, -6 over three it lives
// through) and is left uncoloured, so the loop pushes through a copy of ESI. The flag typed `byte` 23; the text
// definition named in the text loop for its call 23; the text loop, the model loop and the block-18 inner loop each
// written as a `while` with the step at the end 23 (all the same code). Body unchanged.
// AC697: the text and model resets still trade MOV and AND. The last
// animation push still copies ESI to EAX. Saving idle state 193. For
// text/model/both, selecting the recipient 36/31/41, testing child
// then activity 23/23/23, activity then child 26/32/35. Selecting the
// recipient or testing eligibility for all indexed children 149/23.
// Querying pane and activity together, starting the index at the test,
// at entry or on success: pane result 149/25/66, success result 154/25/66,
// both together 168/181/168. Applying saved activity with the live screen
// for all passes, the last two or models 56/23/23, with its animation
// record 56/23/23.
// M3 lane 15 r223 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the
// flag typed `long` 140 (419 B); typed `dword` 140 (419 B); the block-18 inner counter typed `short` 86 (420 B); the
// model count read once into a `long` ahead of its loop 156 (424 B, first +0xa); the text count read once so 62
// (421 B). Body unchanged.
// AC699 tested a memcpy template for animation (models, texts, both, first three
// lists, indexed lists, all) 31/55/63/149/157/164. Copying count or table for
// models 174/41, texts 73/59, both 191/68, grids 102/93, all 248/203. The 174
// and 191 push through ESI but spill the model index and add calls.
// Copying the grid byte, both grid bounds or all six bounds 99/120/265.
// Direct memcpy for the model or text animation type 23 each (same code).
// A long count copy, a combined copy and test, or a test selecting the count
// by data member for models, the final two or all outer loops 23/23/140 each.
// Publishing the index at scope exit after a successful creation, on leaving
// the iteration, with the index reserved before creation or with the factory
// result captured directly, for models, grids or all indexed lists 23 each.
// AC701: advancing the grid cell at the call or on return 36 each. Taking the current
// index and advancing before the lookup for grids, groups, bitmaps, models, texts or
// both final lists 91/119/171/41/59/70. Advancing on return for texts, models, both,
// groups or bitmaps 33/36/46/116/167. Checking the live bound and returning the
// child through an output for models, texts, both, grid cells, groups or all four
// 35/27/46/69/98/113. Returning the comparison for models, texts, both or cells
// 18/58/54/84. Positive branch for models or both 35/46. NOT kept: one-caller helper.
// The 18 uses SETL and TEST at the loop top and loses the signed back edge. Both
// resets still differ and the model animation still copies ESI to EAX.
// Keeping the pane and index together from lookup or after it 143 each, adding
// the parent 144, activity or a member walk 146 each, unchanged with separate
// final passes. A local index with the parent, activity or member walk, all lists
// together / final passes separate 24/24, 54/54, 54/54. NOT kept: grouped state.
// AC704 still has the reversed text and model clears and extra ESI copy at the model push.
// Returning owner and child together for models, texts, both or all lists 24/30/28/144,
// as success outputs 23/23/23/159. Adding the ordinal for models or models and bitmaps
// 70/228. Resolving owner and definition at the signed bound for models, texts or both
// 35/27/46, returning the comparison 18/58/54. The 18 is held as a patch. Its one-caller
// helper groups the owner with a one-use definition pointer in the loop test. Both
// changes need a match. SETL and TEST replace the signed back edge.
// Advancing the byte offset at lookup for grid, group, both, text, model or both final
// lists gave 48/44/67/35/74/74 with a guarded loop and 51/46/72/36/69/69 with a for loop.
// The 74 pushes through ESI but spills the ordinal and uses EBX for the offset.
// An initial ordinal of NONE for no pane with a NONE or sign test 167/161. Establishing
// it before or after activity, or returning it with pane or pane and activity outputs,
// 66 each. These match the model loop but zero the grouped lists with EBX.
// Returning pane and starting index by value with zero or NONE on failure 152/167,
// returning the pane with an index output 25/164. The 25 gets the text AND but moves
// the initial XOR before the pane call and keeps the model AND and screen copy.
// M3 lane 6 r318 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the
// text element bound as an `s_text_block &` and passed by address 23 (same code); the bitmap element so 160 (429 B,
// first +0x9); the text and model elements so 23 (same code); the bitmap, block-24, text and model elements so 159
// (428 B); the bitmap and text elements so 160 (429 B). Body unchanged.
// M3 lane 8 r314 (reduced-image screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B).
// Retail's five offset resets: bitmap, block-24, block-18 and model copy the zeroed counter's register (`mov`), only the
// text loop stores the folded constant (`and`); ours folds the model loop's instead. Forms: the text test written
// `animating && text` 26; the animating flag typed `byte` 23; the model's definition as `pane->models + i` 23; the
// block-18 inner counter declared in its `for` 23; the text test nested as `if (text) { if (animating) ... }` 23.
// Body unchanged.
// AC717: carrying the signed continuation test or refreshing the count after each iteration
// scored 23 each for models, texts, both, grids or groups. Copying the screen at creation for
// models or texts 23 each. Pairing owner and element inside the model, both final or all
// loops 23/23/159, owner and ordinal for models or both 23/23.
// Ending on a null parent, pane or table-field pointer after exhaustion for models, texts
// or both 82/76/92, 94/100/123 or 96/105/130. Selecting the parent again for each model or
// text 89/83. The 76 and 83 get both offset resets and the model push through ESI but use
// EBX for the grouped resets and add a conditional move and branches to the text loop.
// Keeping the signed decision separate and acquiring the parent on first entry for texts
// or models 60/39, on every successful bound check 68/46. Both resets and the copy return.
// Returning the animation type or record through an output only when active scored 23
// each for models, texts, both or all lists. Testing the next index before advancing
// from NONE for models, texts, both, cells, grids, groups, bitmaps or groups with
// grids and cells scored 159/64/88/87/61/52/169/125. A template taking the factory
// for groups and models, bitmaps and models, or all three (shared then local start)
// scored 249/238/295/316 with field references and 258/243/331/336 with member
// pointers. Both changed factory conventions. For models, texts, both, grids or
// groups, clamping negative counts to zero only on entry scored 46/65/77/100/125,
// only on refresh 78/51/93/70/104. The model refresh restores MOV and the direct
// ESI push but clears earlier offsets from EBX and branches on the new count.
// Advancing only on a successful next test scored 86/63/105/99/114. For models,
// texts or both, clearing a continuation flag on exhaustion scored 62/84/114,
// returning success from a checked step 78/56/90.
// M3 lane 8 r315 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the model
// loop on its own `short` counter (its value0a store then needs no cast) 152 (421 B); the text loop on its own `short`
// counter 55 (416 B: a `movsx` latch and an `imul` element address); the flag as `function_22f0ff(...) ? true : false`
// 141 (419 B); the block-18 element bound as an `s_widget_block_18 &` (its address passed to the call) 23 (same code);
// the text loop on its own counter zeroed at its declaration beside `i` with no reset in its `for` 139 (421 B). Body
// unchanged.
// AC727: returning the parent and model element together by value before creation scored 2 at
// 414 bytes with the element selected inside the helper or at the call. The push uses ESI.
// Only the text MOV and model AND are reversed. NOT kept: one-caller helper and grouped
// inputs, held as a patch. Text inputs 34 either way, model parent with ordinal 147, adding
// activity to the model inputs 68. A template for models, texts, both or bitmaps with groups
// and models 31/38/44/149, including activity 85/71/100/195.
// Setting the ordinal after the positive count test for models, texts, both or groups and
// grids 70/26/71/27, deferring the model parent 23, carrying availability for models, texts
// or both 77/61/85. Testing for a pane in the last one, two, three or all loops 71/58/91/155,
// separate pane blocks for the last two or each list 23/167, short-circuit or conditional
// activity 167/163, text test alone 64. Zero count on a missing pane for texts, models or
// both 79/45/77, on entry for texts or both 92/87. Refreshing s_tag_array by fields or
// copy for models, texts, both or groups and grids 75/68/77/133 either way.
// With the model inputs that scored 2, first ordinal before the getter 4 (both AND, early
// XOR), inside the pane test 66. A byte offset advanced after texts, models, both, grids
// or groups 2/74/74/5/5, models with the early ordinal 31. Returning zero and count for
// texts, models or both 62/41/72, refreshing the end for texts or models 62/41, stepping
// the lower bound 71/49. Sharing the lookup with bitmaps, groups, grid cells or grids
// 153/98/83/84, groups with cells or grids 114 each, bitmaps and groups 152, adding cells
// or grids 157 each. Returning ordinal and element for texts, grids or bitmaps 2/83/156.
// Returning s_tag_array at each use for models, texts or both 92/79/104, at the index
// test for models or texts 79/64.
// Selecting the model by offset at the call with the first ordinal before or after the
// getter 31/74, signed offset inside the lookup with the early ordinal 31.
// Returning the first index for texts or models with the screen 62/51, the pane 64/157,
// the byte offset before entry 14/34 or after the guard 57/71. The 62 has the right model
// loop but introduces IMUL and takes the screen early for texts.
// With the model inputs, returning the first index and pane, comparing count first, then
// starting a byte offset in the guarded text loop gives 1 at 414 bytes. Only the model clear
// at +0x15a is AND instead of MOV. NOT kept: one-caller helpers, grouped inputs, flipped
// entry comparison and hand-inverted text loop with a second cursor, held as a patch.
// That entry form for models 138. Returning the screen for texts 49 gets both clears but
// takes EBX early and omits the ECX copy. Using it only at creation 17 or animation 1.
// Returned pane for text entry or body alone 1 each, continuing it through models with a
// separate or shared index 120 each. Returning text activity 73, explicit model offset 74.
// Carrying the screen slot and reading once for text creation, animation or both 97/97/93.
// Carrying the table or count field 66/67, short starting position 66, first bitmap index
// inside the pane block 66.
// A separate model entry test before or after initialization or returning on empty 1 each.
// Explicit offset after the guard with the ordinal advanced first or second 1/74. Starting
// both after the guard with the ordinal advanced at the test or first 3/1. Sharing the
// text offset with models and setting the ordinal before or after the guard 74/7.
// Grouping model index and offset, starting the index before or after entry 76/6, with
// an advance method or chained initialization respectively 76/6. Returning the pane for
// both guards and stepping the returned or separate model index 3/32.
// Using the returned screen through models after text animation, creation or both 66/66/62.
// Seeding the common index from the first text position with pane or screen 55/17.
// AC730 byte-matched this function (0 at 414 bytes) with file-local walk records
// returned by value (index plus a copy of the pane pointer) for both lists, a by-value
// record grouping the screen and model element passed to function_22fa5b and read back
// for the animation type, and the model byte offset seeded from the walk index. HELD as a
// patch: record copies of pointers bound only to shape the code count as steering, even
// with a match. Controls: element and screen passed directly 24, positions set at the
// calls without the records 2, model offset started from a literal zero 1, model index
// advanced in the loop test 2, a top-tested model loop 33.
// AC732 without grouped inputs or pointer copies. The text and model clears remain
// reversed and the last animation push copies ESI. At child completion for models
// or all single-child lists, returning the next ordinal or consuming the current one
// scored 23 each. Passing the factory result directly for models or all numbered children,
// or returning the next ordinal from creating and animating models, texts or both 23 each.
// Checking the signed index in the complete child step for models, texts or both scored
// 35/27/46, returning the saved comparison for models or texts 18/58. Returning the next
// index or NONE at exhaustion 17/31/26, checking the next position after setup 35/52.
// NOT kept: one-caller helper. The 17 at 414 bytes, held as a patch, tests the model
// displacement against -0x4c and keeps the screen copy.
// Direct arguments, literal zero displacements and the model index stepped first scored
// 23 for both lists or either alone. Both positions after the guard for both lists or
// models 71/70, both increments in the tests 22, shared offset 26. NOT kept: loop shape.
// Advancing after creation for models, texts or both 66/32/66. The 66 pushes from ESI
// but clears earlier offsets from EBX. Passing an optional animation record to each list
// for models, texts or both 193/82/187, optional parent 187/73/182, live record and
// separate activity 23/23/23.
// Testing the returned index by sign for models, texts or both scored 27/27/41,
// returning the number processed so far or zero on exhaustion 17/31/26.
// M3 lane 15 r226 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23): the bitmap and
// block-24 definitions as `pane->bitmaps + i` / `pane->blocks_24 + i` 23 (same code); the pane assigned inside the
// test, `if ((pane = screen->get_current_pane()) != NULL)`, 25 (first +0xb); the model's animation type read through
// the new child's parent link 24 (417 B: the push base becomes a load of that link); the type read through the screen
// cast to its base 23 (same code, the EAX copy stays); the model result declared once ahead of the model loop 23 (same
// code). Body unchanged.
// M3 lane 6 r321 (h2m fast with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B). Allocator view:
// the model loop's screen piece (priority 4, then 10 in a later pass) and the text loop's stay uncoloured, and a
// forced-ranking search (24 builds) found nothing below 23. Forms: the model's animation type named inside its
// `if (model)` block 23; the flag bound as `bool const &` to the getter's result 23; the flag seeded false and set true
// under a test of the getter 150 (424 B); the model loop's counter reset as its own `i = 0;` ahead of `for (; ...)` 23;
// the text loop's so 23; the model's value0a index named as a `short` at the model loop body's top 23 (the 23s the
// same code). Re-measured: the model and text definition pointers stepped in the `for` 33 (412 B) and 44. Body
// unchanged.
// M3 lane 8 r319 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): the block-18
// inner count read once into a named `long` ahead of the inner loop 89 (420 B); the bitmap loop's test written
// `pane->bitmap_count > i` 25; the block-24 loop's so 26; the block-18 loop's so 26 (each only that loop's compare
// flips); the block-18 inner counter declared ahead of the element pointer 23 (same code). Body unchanged.
// M3 lane 11 r242 (fast screen with the file's ten matched functions, all MATCH each run; control 23 at 416 B): the text
// loop's test `pane->text_count > i` 25 (re-measured); `long i = 0;` above the pane lookup with the text loop on its own
// counter zeroed in the pane block 140 (421 B); the model loop's test `i != pane->model_count` 23 (416 B); the text
// loop's so 25; `long i = 0;` above the pane lookup with the model loop's `!=` test 25. Body unchanged.
// M3 lane 13 r236 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23). On `long i = 0;` above
// the pane lookup (25, re-measured): the block-18 inner counter declared ahead of the element pointer 25; the model's
// index named as a `short` in its `if (model)` block 25; the text loop's tests nested 25; the text and model loops each
// on their own `for` counter together 25 (the 25s the same code). On main's body: a redundant `if (0 <
// pane->bitmap_count)` around the bitmap loop 23 (same code). A forced-ranking search over 16 single decisions (pane
// priority, zero range cuts, reload flags, model/widget/block register picks) found none below 23. Body unchanged.
// M3 lane 6 r325 (fast screen with 0x22facd, 0x22fa5b, 0x22f9bf and 0x230427, all MATCH each run; control 23 at 416 B;
// also a one-object link screen exact for this function): the model loop's bound tested in its body (`for (i = 0;; i++)
// { if (i >= pane->model_count) break;`) 23; the text loop's so 23; both 23; the flag declared `long` 140 (419 B); as
// `byte` 23; 0x22fa5b's definition parameter as an `s_model_block &`, every caller passing the element, 23; the model
// loop's start as `if (!animating) { store; continue; }` then the start and the store 23; the text test as `text ?
// animating : false` 65 (421 B); the model's index held in a `long` named ahead of the start 23; the model's animation
// type through a `long const *` taken ahead of the loops 23 (the 23s the same code). An annealing rewrite search (about
// 1,300 distinct variants) found none below 23. Body unchanged.
// M3 lane 13 r237 (fast screen with 0x22facd/0x22fa5b/0x22f9bf, all MATCH each run; control 23 at 416 B): one result
// local shared by all five loops, declared at the pane block's top, 23; the pane pointer `const` 23; the flag `bool const`
// 23 (the 23s the same code); every loop on its own `for`-scoped counter 73; the shared result local with `long i = 0;`
// above the pane lookup 25. Body unchanged.
// M3 lane 5 r330 (fast screen; control 23 at 416 B): the pane declared in the `if` condition with `long i = 0;` at the
// block's top 66; that with `long i = 0;` above the `if` 25; the text and model results declared in their `if`
// conditions 23; the model's alone 23; the bitmap loop as a `while` with `i++` at its end 23 (the 23s the same code).
// Allocator view unchanged: the screen's model-loop pieces are never coloured, so the push base is a scratch copy of
// ESI. Body unchanged.
// @retail 0x22fc08
void __stdcall function_22fc08(c_class_1473c9 *screen)
{
	s_screen_pane *pane = screen->get_current_pane();
	long i = 0;

	if (pane)
	{
		bool animating = function_22f0ff((c_widget *)screen);

		for (; i < pane->bitmap_count; i++)
		{
			c_class_1a2c81 *bitmap = function_22fa30(screen, &pane->bitmaps[i]);

			if (bitmap)
			{
				if (animating)
				{
					bitmap->start_animation(screen->animation.type);
				}
				bitmap->value0a = (short)i;
			}
		}
		for (i = 0; i < pane->block_24_count; i++)
		{
			c_class_1a2c81 *widget = function_2baf38(screen, &pane->blocks_24[i]);

			if (widget)
			{
				if (animating)
				{
					widget->start_animation(screen->animation.type);
				}
				widget->value0a = (short)i;
			}
		}
		for (i = 0; i < pane->block_18_count; i++)
		{
			s_widget_block_18 *block = &pane->blocks_18[i];
			long j;

			for (j = 0; j < block->count; j++)
			{
				c_class_1a2c81 *widget = function_22fa7d(screen, j, block);

				if (widget)
				{
					if (animating)
					{
						widget->start_animation(screen->animation.type);
					}
					widget->value0a = (short)i;
				}
			}
		}
		for (i = 0; i < pane->text_count; i++)
		{
			c_class_1a2c81 *text = function_22f9bf(screen, i, &pane->texts[i]);

			if (text && animating)
			{
				text->start_animation(screen->animation.type);
			}
		}
		for (i = 0; i < pane->model_count; i++)
		{
			c_class_1a2c81 *model = function_22fa5b(screen, &pane->models[i]);

			if (model)
			{
				if (animating)
				{
					model->start_animation(screen->animation.type);
				}
				model->value0a = (short)i;
			}
		}
	}
}

/* the models and bitmaps of a widget set of the user interface globals */
// @retail 0x22facd
void function_22facd(c_class_1473c9 *screen, short set_index)
{
	bool animating = function_22f0ff((c_widget *)screen);

	if (set_index >= 0 && set_index < 0x20)
	{
		s_type_954545 *globals = ui_definition_get();

		if (globals && set_index < globals->widget_set_count)
		{
			s_widget_set *set = &globals->widget_sets[set_index];
			long i;

			for (i = 0; i < set->model_count; i++)
			{
				c_class_1a2c81 *model = function_22fa5b(screen, &set->models[i]);

				if (model && animating)
				{
					model->start_animation(screen->animation.type);
				}
			}
			for (i = 0; i < set->bitmap_count; i++)
			{
				c_class_1a2c81 *bitmap = function_22fa30(screen, &set->bitmaps[i]);

				if (bitmap)
				{
					if (animating)
					{
						bitmap->start_animation(screen->animation.type);
					}
					bitmap->value0a = (short)-i;
				}
			}
		}
	}
}

/* ---- the panes ---- */

/* builds the screen's current pane: its buttons or its list, then the rest
   of its widgets */
// @retail 0x22f6ca
void function_22f6ca(c_class_1473c9 *screen, s_screen_layout *layout, bool rebuild)
{
	if (rebuild || (screen->value5f0 >= 0 && screen->value5f0 < layout->count))
	{
		long i;
		s_screen_definition *definition = function_22f871(screen);
		s_screen_pane *pane = screen->get_current_pane();

		if (definition && pane)
		{
			screen->value68 = pane->value02 - 1;
			if (rebuild)
			{
				for (i = 0; i < pane->button_count; i++)
				{
					c_class_1a2c81 *button = layout->lists[screen->value5f0].widget[i];

					if (!button)
					{
						break;
					}
					screen->add_child(button);
					function_253cff((c_class_19b8b1 *)layout->lists[screen->value5f0].widget[i]);
				}
				if (pane->list_count > 0)
				{
					screen->add_child(layout->lists[screen->value5f0].list);
					function_24bc12(layout->lists[screen->value5f0].list, rebuild);
					goto configure_list;
				}
			}
			else if (layout->lists[screen->value5f0].type > 0)
			{
				long count = layout->lists[screen->value5f0].type;

				if (pane->button_count <= count)
				{
					count = pane->button_count;
				}
				for (i = 0; i < count; i++)
				{
					screen->add_child(layout->lists[screen->value5f0].widget[i]);
					function_253cff((c_class_19b8b1 *)layout->lists[screen->value5f0].widget[i]);
				}
			}
			else if (layout->lists[screen->value5f0].list)
			{
				screen->add_child(layout->lists[screen->value5f0].list);
				function_24bc12(layout->lists[screen->value5f0].list, false);
configure_list:
				if (definition->flag1)
				{
					layout->lists[screen->value5f0].list->notify_screen = true;
					s_list_head *head = &layout->lists[screen->value5f0].list->head80;
					s_list_head *const *head_reference = &head;
					delegate_register(*head_reference, (c_list_item_delegate *)&screen->delegate);
				}
			}
			function_22fc08(screen);
		}
	}
}

/* the title: its text and size come from the definition */
// @retail 0x22fda6
void __stdcall function_22fda6(c_class_1473c9 *screen)
{
	s_type_954545 *globals = ui_definition_get();
	s_screen_definition *definition = function_22f871(screen);
	word name[0x100];
	short pane_value;
	color4f color;
	long font;
	s_widget_bounds bounds;

	name[0] = 0;
	pane_value = screen->get_first_pane_value();
	color.alpha = 1.0f;
	color.red = 0.7f;
	color.green = 0.7f;
	color.blue = 0.7f;
	font = 1;
	if (definition ? (bool)(definition->no_title == 0) : true)
	{
		bounds.left = -100;
		bounds.right = 100;
		bounds.top = 100;
		bounds.bottom = 80;
		screen->add_child(&screen->title);
		if (globals)
		{
			color = globals->title_color;
			if (definition)
			{
				if (definition->flags & 1)
				{
					font = globals->title_fonts[3];
					bounds = globals->title_bounds[3].title;
				}
				else if (definition->flags & 8)
				{
					font = globals->title_fonts[2];
					bounds = globals->title_bounds[2].title;
				}
				else if (definition->flags & 0x10)
				{
					font = globals->title_fonts[1];
					bounds = globals->title_bounds[1].title;
				}
				else
				{
					font = globals->title_fonts[0];
					bounds = globals->title_bounds[0].title;
				}
				screen->title.function_253b1a(definition->title_string_id);
				function_08cc20((s_name_buffer *)name, (const wchar_t *)screen->title.function_22f52e()->function_22f52e());
			}
		}
		function_2538a6(&screen->title, pane_value, (short)font, 1, &color, &bounds);
		c_class_22cc8e *text = screen->title.function_22f52e();
		c_class_22cc8e *const *text_reference = &text;
		(*text_reference)->value14 |= 2;
		screen->title.function_22f52e()->set_text(name);
		screen->title.value6a = 0x7fff;
	}
}

/* the subtitle: the user's gamertag */
// @retail 0x22ff53
void __stdcall function_22ff53(c_class_1473c9 *screen)
{
	s_type_954545 *globals = ui_definition_get();
	s_screen_definition *definition = function_22f871(screen);
	short pane_value = screen->get_first_pane_value();
	word name[0x100];
	color4f color;
	s_widget_bounds bounds;

	name[0] = 0;
	color.alpha = 1.0f;
	color.red = 0.7f;
	color.green = 0.7f;
	color.blue = 0.7f;
	wcsncpy((wchar_t *)name, L"", 0xff);
	name[0xff] = 0;
	bounds.left = -100;
	bounds.right = 100;
	bounds.top = -100;
	bounds.bottom = -120;
	screen->add_child(&screen->subtitle);
	if (globals)
	{
		color = globals->title_color;
		if (definition)
		{
			long subtitle_type = definition->value06;
			color = definition->subtitle_color;
			if (definition->flags & 1)
			{
				bounds = globals->title_bounds[3].subtitle;
			}
			else if (definition->flags & 8)
			{
				bounds = globals->title_bounds[2].subtitle;
			}
			else if (definition->flags & 0x10)
			{
				bounds = globals->title_bounds[1].subtitle;
			}
			else
			{
				bounds = globals->title_bounds[0].subtitle;
			}
			function_253bc9(&screen->subtitle, subtitle_type);
			function_08cc20((s_name_buffer *)name, (const wchar_t *)screen->subtitle.function_22f52e()->function_22f52e());
		}
	}
	function_2538a6(&screen->subtitle, pane_value, 1, 2, &color, &bounds);
	screen->subtitle.function_22f52e()->set_text(name);
	screen->subtitle.value6a = 0x7fff;
}

/* builds the screen from its definition: its title and subtitle, its panes
   (each pane a child of the layout's container when there are several) and
   its widget set */
// @retail 0x22f8df
void c_class_1473c9::build(s_screen_layout *layout)
{
	s_screen_definition *definition = function_22f871(this);

	function_22fda6(this);
	function_22ff53(this);
	if (definition)
	{
		bool rebuild = layout->count == NONE;

		value5f4 = TEST_FIELD_BIT(definition->flag5);
		if (definition->pane_count > 0)
		{
			s_screen_pane *first_pane = definition->panes;

			if (definition->pane_count > 1 && layout->container)
			{
				c_class_1473c9 *pane = (c_class_1473c9 *)layout->container->child;
				short i;

				value5f0 = 0;
				value68 = first_pane->value02 - 1;
				add_child(layout->container);
				for (i = 0; i < definition->pane_count; i++)
				{
					pane->value5f0 = i;
					function_22f6ca(pane, layout, rebuild);
					pane = (c_class_1473c9 *)pane->next;
				}
			}
			else if (definition->pane_count == 1 || definition->flag1)
			{
				value5f0 = 0;
				function_22f6ca(this, layout, rebuild);
			}
			function_22facd(this, definition->widget_set - 1);
		}
	}
}
