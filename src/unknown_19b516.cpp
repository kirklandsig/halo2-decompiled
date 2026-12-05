// @flags /O1 /arch:SSE /Gr
/* UNKNOWN_19B516.CPP: the methods of the widget class whose vtable is at
   0x4594e0 */

#include "unknown_11c920.h"
#include <xtl.h>
#include <xonline.h>
#include "globals.h"
#include "unknown_19b516.h"
#include "unknown_234c64.h"

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);

dword g_54d5b8;


// @retail 0x24bb60
void c_class_1474e8::v17()
{
	c_list_view *list = (c_list_view *)this;
	c_class_14750b *items = (c_class_14750b *)list->get_first();
	long count = list->get_count();
	word flags = user_flags;

	for (long i = 0; i < count; i++)
	{
		c_class_14750b *item = &items[i];

		item->set_user_flags(flags);
		add_child(item);
	}
}

// @retail 0x19b516
void *c_widget::v2()
{
	return sub88;
}

// @retail 0x232d3f
long c_widget::v3()
{
	return 0x10;
}

// @retail 0x24bb9c
void c_class_1474e8::v1()
{
	c_class_1a2c81::v1();
	function_24c0c4((c_widget *)(void *)this);
	if (!is_in_window() && child)
	{
		v7(child);
		function_24c610(child, (c_widget *)(void *)this);
	}
}

// @retail 0x24bbd0
void c_class_1474e8::v2()
{
	if (value7f)
	{
		s_record_pool *p = data;
		if (p)
		{
			data_dispose(p);
			data = 0;
		}
	}
	c_class_1a2c81::v2();
}

// @retail 0x24bd61
void c_class_1474e8::v3()
{
	if (function_24c63e((c_widget *)(void *)this))
	{
		word value = value74;
		if (value)
		{
			value74 = value - 1;
		}
	}
	if (function_24c676((c_widget *)(void *)this))
	{
		word value = value76;
		if (value)
		{
			value76 = value - 1;
		}
	}
	c_class_1a2c81::v3();
}

// @retail 0x22e930
void c_class_1a2c81::v5(s_widget_event *event)
{
	set_animation((s_type_0cfb31 *)event);
	for (c_class_1a2c81 *widget = child; widget; widget = widget->next)
	{
		widget->v5(event);
	}
}

// @retail 0x230130
long c_class_1474e8::v6()
{
	return value78;
}

// @retail 0x22eb8c
void c_class_1a2c81::v7(c_class_1a2c81 *widget)
{
	if (widget)
	{
		widget->function_22ecb4_2(true);
		for (c_class_1a2c81 *item = widget->child; item; item = item->next)
		{
			if (item->has_valid_type())
			{
				widget->v7(item);
				break;
			}
		}
	}
}

// score 2 (was 2): only the loop's shared tail differs: retail copies the next widget to ESI and tests ESI,
// ours tests EAX before the copy (`test eax, eax; mov esi, eax`).
// Before round 9, score 12 (was 20): only the entry differs: retail finds the first widget in EAX/EDX, saves ESI after it
// and joins the loop's `mov esi, eax; test esi, esi` tail; ours finds it straight into ESI (push first).
// Forms with the old candidate copied at the loop head (all 20 unless given): shared widget view; immutable
// current 26; initial/later/both reverse for; current initially empty; direct existing predicate/focus;
// inline/noinline eligibility declarations 44/20; focus declarations; single search cursor 41; proven
// initial candidate do-while 37; eligibility in loop admission 47; named eligibility result; shared success
// exit/current for; role names; separate entry result and entry-for 42/42; failure continue; for plus
// break; initial/both result arms 20/21; entry reverse lifetime; scoped widget 26; scoped result arms 21;
// scoped reverse lifetimes 26; selected-widget success tail 47 (with initial result arms 47); copy before
// the loop and at its tail; for-walks to the first sibling; forceinline next-or-first helper in a for
// loop 42 (out of line 72); helper with the head copy 42; one cursor stepped at the loop top 64.
// The ternary step (`widget = next ? next : first sibling`) keeps the body as retail: 12; the same as a for
// loop, through a next-or-first ternary helper, with an if/do-while entry guard, or `widget = this` first 12;
// a named entry result 35 (entry as retail, but the inverted loop tests the name, so no shared tail).
// From another lane (all with the old candidate copy): candidate-tested while with a body widget 26; one
// stepping loop from this 64; break then focus under if (widget) 47; widget assigned before the loop and at
// its end 20; first-sibling walk local 20.
// Round 9: the base class's next_wrapped (a single-exit `result` set in an if/else) at the entry and the
// step 2 (the result is not merged into ESI at the entry, so the entry joins the shared tail as retail);
// harness screens on the twin 0x22ec1b: the same helper as a ternary or with an early return 12; a result
// from a ternary, a reassigned parameter, an out pointer or a NULL-initialised result 2 each; a `break`
// with the focus after the loop, the search in the loop condition or a do-while under a test 2 to 6.
// Round 55 (real, v17 unchanged at 2): widget declared, then assigned, tested `!= NULL` 2; ineligible arm
// stepping with `continue` 2; for loop with the helper at both ends 2; `break` in place of the return
// 2; the widget held as the base class pointer with casts at the calls 2.
// Round 101: direct base traversal at entry, step or both; a named or function-scope next result;
// explicit else, this entry, failure return or derived step qualification; a loop-local current: all 2;
// a 2400 s permuter run, initial-build compiler hang.
// Round 49 (--fast; a /FAs compile of this file reproduces the tail exactly): a `next` local set at the entry
// and the step with `while ((widget = next) != NULL)` 2; `while (c_widget *widget = next)` 2; `next` as the
// base class pointer 2; a guarded do-while ending `while ((widget = widget->next_wrapped()) != NULL)` 2, with
// the entry assigned in its `if` 2. Compile-only: the copy-then-test tail appears only with one helper call
// in the loop condition (`widget = this` first), which keeps one walk (the listed 64).
// Round 31 (lane 17, fast): entry helper into a `next` local, `while ((widget = next) != NULL)` with the step
// as an if/else into `next` 2; the same with the entry also an if/else 39 (92 bytes); the step as a
// `following` local (the link, then the first sibling when NULL) 2; a guarded do-while with the if/else step
// 35 (92 bytes); the base class's next_wrapped made an out-of-line function (plain check: LTCG keeps the
// call, 74 at 53 bytes; 0x2c8f56 76).
// Round 53 (m3 lane 15, fast): next_wrapped at the entry with a ternary step 35 (92 bytes); a ternary entry
// with next_wrapped at the step 42 (90); the base helpers as `result = next; if (!result) result = first
// sibling` 42 (90; the twins 42/44/44); the search in the loop condition with the focus after it 37 (94);
// the step through a block-scoped `following` local 2.
// Round 114: direct base eligibility/focus calls 2/2; `!!widget` 2; eligibility `!= false` 2 and `== true` 4;
// ternary null condition 2; guarded found loop with `!found && widget` 2; pre-tested `widget && !found` 62;
// guarded `widget && !found` 63; pre-tested `!found && widget` 32 (84 bytes). Original body restored.
// Round 65 (m3 lane 13, fast): `__assume((dword)widget != 1)` after the step 2, after the entry and the step 2; an empty do-while at the loop head or after
// the step 2/2; guarded do-while with `break` 2; `self` and `candidate` locals 2; a forceinline presence helper as the condition 2; `found` flag with
// `widget && !found` 56 (106 bytes).
// Round 140 (lane 8, fast; the base helpers in screen_widgets.h changed, checked with v17, 0x2c8f56 and
// 0x2c8fb4): first_sibling testing a `previous` local 41 (92 bytes; 0x2c8f56 41); next_wrapped as
// `if (!next) result = first_sibling(); else result = next;` 2; as `if (!next) return first_sibling();
// return next;` 2 (0x2c8f56 12); first_sibling as an empty-body for loop 2, as a guarded do-while 2.
// Header restored. A compile-only build keeps `test eax, eax; mov esi, eax` in every helper form.
// Round 98 (m3 lane 12, fast, all four walkers): the wrapped helpers walking one `result = this` in place 52 (98 bytes; the
// button pair 54, 104); the walk started at `this`, stepped once before the loop 2; the helpers as `result = link`, walked in
// place when NULL 42 (90; 44, 96); the walk helpers as const members 2; an entry guard with a search loop that returns when the
// step is NULL and the focus after it 32 (84; the button pair 2, the same code). Compile-only: an in-place if/else step gives
// the copy-then-test tail, but every in-place entry then lets the compiler drop the entry test (the widget is known non-NULL)
// or load it straight into ESI, and a helper entry keeps its own test.
// Round 158 (m3 lane 5, fast): a for loop with `widget != NULL` 2; the eligibility test negated with the step in
// the then-arm 2; `while (widget != NULL)` 2; `this->` on the focus call 2; the widget declared, then assigned 2.
// @retail 0x22ebc3
void c_class_1a2c81::v8()
{
	c_class_1a2c81 *widget = next_wrapped();
	while (widget)
	{
		if (widget->has_valid_type())
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->next_wrapped();
	}
}

// score 2 (was 2): only the loop's shared tail differs: retail copies the previous widget to ESI and tests
// ESI, ours tests EAX before the copy (`test eax, eax; mov esi, eax`).
// Round 52 (lane 13, fast): the eligibility result as a named bool 2; a `found` result set in a for loop
// with the focus after it 56 (101 bytes); `while (widget != NULL)` with `this->` at the entry 2; one `goto`
// to a single focus exit after the loop 2; the eligibility test negated with the step in the then-arm 2.
// Before round 9, score 12 (was 20): only the entry differs: retail finds the first widget in EAX/EDX, saves ESI after it
// only the entry differs: retail finds the first widget in EAX/EDX, saves ESI after it
// and joins the loop's `mov esi, eax; test esi, esi` tail; ours finds it straight into ESI (push first).
// Forms with the old candidate copied at the loop head (all 20 unless given): entry/repeat/both link
// cursors; entry/repeat/both last-widget results; link for scans; selected declaration first; transient
// entry scope 42; eligibility condition 44; rejection arm; previous branch 21; one search cursor 21; role
// names; fallback declaration order; native traversal/entry scan 42/repeat scan/next cursors/candidate;
// direct existing methods; native selected lifetime 26; native success tail 47; walk from `widget = this`
// with separate entry/step results 42 (90 bytes); prev link per branch 21; NULL-initialized widget; own
// prev local 21; forceinline previous-or-last helper at entry and step 42 (90), plain inline 72 (55);
// eligibility as bool/byte/short/long 20/20/42/40; base-class candidate with a cast copy; prev read
// before the eligibility call 20; `while (c_widget *widget = candidate)` 20; helper in the loop
// condition from `widget = this` 64 (63); single-variable do/while walk as 0x2b41ea 69 (58).
// The ternary step (`widget = prev ? prev : last sibling`) keeps the body as retail: 12; the same as a for
// loop, through a previous-or-last ternary helper, with an if/do-while entry guard, `widget = this` first
// or a named previous 12; a named entry result 35 (92: entry as retail, but the inverted loop tests the
// name, so no shared tail); ternary into the head-copy candidate 39 (92); last-sibling helper with its own
// next cursor 21; early-return helper 43; eligibility in the loop condition with focus after 44 (92).
// Round 9: the base class's previous_wrapped (a single-exit `result` set in an if/else) at the entry and
// the step 2; a result from a ternary 2; the copy before the loop with ternary steps 35 (92 bytes); the
// helper at the entry and a ternary step 3 (92 bytes, harness); reassigned parameter, out pointer,
// NULL-initialised result, member function, `break` with the focus after the loop, for loop, do-while
// under a test, `continue` arm 2 each (harness); the helper's own walk loop 12 (harness).
// Round 126 (real, 12 unless given): the step as if/else into the widget 12; entry and step both if/else
// 12; entry as if/else 12; the step through a named previous local 12; if-form entry into a head-copy
// candidate with a ternary step 39 (92). Screened (one-link LTCG): ternary head copy in while/for 33 (40
// instructions); head copy as the body's first statement or in an if/do-while: base code; the widget
// passed to a forceinline search helper: base code; an out-of-file previous-or-last function is not
// inlined at /O1 (called). Retail's entry result stays a scratch value copied in the shared loop head.
// Round 51 (LTCG env link of this file, equal to the full listing): the step, the entry or both through
// the base class's helper directly 2; entry and step through two distinct helpers (separate result
// symbols) 2; the NULL-first if/else helper 2; ternary helper at both 17; `result = previous; if
// (!result) result = last_sibling();` at both 20 (90 bytes, entry straight into ESI), written-out walk
// 20; early-return helper at both 17; the if/else step into the widget gives retail's tail but its
// entry its own `test eax, eax; push esi; mov esi, eax; je` (92 bytes); that step with an early-return,
// `if (!result)`, ternary or out-reference entry 17 each (entry computed into ESI and threaded).
// Round 11 (lane 2): retail's head is the widget phi (copies from EAX on every incoming edge, merged);
// the step as an if/else into the widget (last_sibling in the else arm) gives exactly that tail, but the
// entry then either keeps its own rotated test on the scratch value (helper entry) or is computed into
// ESI and threaded into the body (if/else entry). Real: helper entry + if/else step 35 (92 bytes); if/else
// entry and step 12; `widget = previous; if (!widget) widget = last` entry with if/else step 41 (86
// bytes); `break` with the focus after the loop, if/else step 37 (94 bytes); head-copy candidate with an
// if/else step 2 (same code). Harness grid (entry helper/ternary/if-else/inverted if-else/assigned then
// fallback/from a `this` widget x step helper/ternary/if-else/inverted/named previous x while/guarded
// do-while, 60 forms): only helper/helper gives 2; the walk written with its own local in the step, an
// inner do-while in the step, and the search in the loop condition do not keep the entry scratch; a 600 s
// permuter run (55 tries) found none below 2.
// Round 213: native wrapped cursor 2; focus then break 2; focus common exit 2; for with focus/break 2;
// native focus/break 2; widget selected result 16; native selected result 16; focus terminates cursor 2;
// original executable source restored.
// Round 16 (lane 2): `while (widget != NULL)` 2; a free forceinline previous-or-last helper taking the
// widget 2; the loop variable typed as the base class with its methods 2; the c_widget wrapper plain
// inline 72 (55 bytes, called); an early return when the entry finds none, then a do-while 2.
// Round 60: empty-entry guard with a helper-fallback if/else step 35; helper-fallback ternary step 35;
// helper-fallback ternary entry 42; ternary entry and step 12; helper-fallback if/else step 35;
// helper-fallback if/else entry 13; if/else entry and step 45; single-exit goto with if/else step 35.
// Original executable body restored.
// Round 116 (lane 8, fast): `register` widget 2; the step in an `else` arm of the eligibility test 2; the step
// through a named `previous` local 2; `do { if (!widget) return; ... } while (true)` (diagnostic) 2; `break` with
// the focus after the loop 37 (94 bytes). Retail's copy-then-test head is what follows a call result (13 such heads
// in retail, all after calls); a test-before-copy head occurs only 4 times in all of retail.
// Round 87 (m3 lane 12, fast): the c_widget previous_wrapped wrapper with a named base result 2; the eligibility
// test inverted with the step in its then-arm 2; the found arm ending the loop with `widget = NULL` (step in an
// else arm) 2; the eligibility read into a bool local 2; a for loop with `!= NULL` and a `continue` on the
// ineligible widget 2. Diagnostic: `#pragma optimize("t", on)` 62 (the eligibility call is inlined). Retail's
// copy-then-test heads follow iterator calls everywhere except these four widget walks.
// Round 139: current declared in the condition 2; a base result converted in that condition 2; a const current
// copied at the body's head 2; the step assigned in a do-while condition 2; a function-scope current assigned in
// the while condition 2; the direct two-arm step with a condition-declared current 2; native base traversal and
// calls with that condition 2; base entry/step with a derived condition value 2. Original body restored.
// Round 72 (m3 lane 10, fast): a done flag at the loop head, `while (!found && widget)` 32 (84 bytes: retail's copy-then-test and
// `push esi`, but the loop stays top-tested and shares one exit); `do {} while (false);` between entry and loop 2, with the if/else step
// 35 (92 bytes); results bound to const references at entry and step 2; widget initialised to NULL with a named first value and if/else
// entry and step 12. One-file harness (exact here): a separate first value at the entry always takes the widget's register and its test
// is threaded into the body; the long-typed result, a named long first value and a `this` widget change nothing.
// Round 77 (m3 lane 1, fast): the wrapped helpers defined out of the header as forceinline members in this file
// (the twins then inline them across files) 2, so the tail is not a cross-file inlining effect; the helper results
// through a `(c_widget *)(dword)` round trip 2; helper entry, the step as an in-place if/else and a `for (;;)` head
// return 35 (92 bytes); the c_widget wrappers returning a named result 2; the entry as `prev ? prev :
// previous_wrapped()` 42 (90). Scan: retail has no `test eax, eax; mov esi, eax` anywhere; its only test-before-copy
// head is 0x7f190's `for (long j = used; ...)` init, where the copied value stays live after the copy.
// Round 58 (m3 lane 2, fast): a `start` local for this at the entry and the focus call 2; `NULL != widget` 2; a
// `c_widget &found` in the found arm 2; the step taken before the eligibility test through a `current` local 38 (94
// bytes); the loop also ending at `widget != this` (diagnostic, not retail's test) 34 (92). Scan: retail has no
// out-of-line copy of the previous-or-last walk (its only instances are inside 0x22ec1b and 0x2c8fb4), so the
// copy-then-test head does not come from an LTCG-inlined call; a plain compile of this file does not reproduce
// the callees' register conventions, so screens need the one-file LTCG link.
// Round 157 (m3 lane 6; one-file LTCG harness with 0x22e37f's file and a derived widget that emits the vtable, exact
// here): retail keeps the widget phi in ESI at the test (each predecessor's copy cross-jumped into the block), ours tests
// the helper result in EAX and copies to ESI only on the body edge. A done flag with the focus inside, `while (!done &&
// widget)` 27 (aligned 8, head on top; fast 32 at 84 bytes), `while (widget && !done)` 45, with the step unconditional 44; a found flag with
// the focus after the loop 27 (fast 32 at 84 bytes), `while (widget && !found)` 47, under `if (widget)` 28; a head-copied candidate 2; a
// block-scoped copy at the body's top 2; `while ((widget = widget->previous_wrapped()) != NULL)` from this 39; a for
// loop with break after the focus 2.
// @retail 0x22ec1b
void c_class_1a2c81::v9()
{
	c_class_1a2c81 *widget = previous_wrapped();
	while (widget)
	{
		if (widget->has_valid_type())
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->previous_wrapped();
	}
}

bool window_manager_channel_window_in_use(long channel, long index);

/* whether a window over the widget's screen's window is in use */
// @retail 0x22ef1b
bool c_widget::function_22ef1b()
{
	bool result;
	c_class_1473c9 *screen = (c_class_1473c9 *)function_22eeee();
	long index = screen->v21();

	switch (screen->v20())
	{
	case 3:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 5:
	case 6:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(4, index) ||
			window_manager_channel_window_in_use(2, 4);
		break;
	case 4:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next ||
			window_manager_channel_window_in_use(3, index) || window_manager_channel_window_in_use(2, 4);
		break;
	case 2:
		result = window_manager_channel_window_in_use(1, index) || g_54d598.window_0.current || g_54d598.window_0.next;
		break;
	case 1:
		result = window_manager_channel_window_in_use(0, index);
		break;
	case 0:
		result = false;
		break;
	default:
		result = false;
		break;
	}
	return result;
}

// @retail 0x24c024
bool c_class_1474e8::v10(s_widget_event *event)
{
	bool handled = false;
	switch (event->type)
	{
	case 1:
		function_24c1c5((c_widget *)(void *)this, -1);
		handled = true;
		break;
	case 3:
		function_24c1c5((c_widget *)(void *)this, 1);
		handled = true;
		break;
	case 5:
		{
			long button = event->param;
			if ((button == 0 || button == 12) && !((c_widget *)(void *)this)->function_22ef1b())
			{
				c_class_1a2c81 *item = get_focused_item();
				if (item)
				{
					long type = *(long *)((byte *)item + 4);
					long datum = *(long *)((byte *)item + 0x70);
					volatile long key = type;
					key = datum;
					function_24c7e4(&item_handlers, (s_event **)&event, (long *)&key);
				}
				handled = true;
			}
			break;
		}
	}
	if (!handled)
		handled = c_class_1a2c81::v10(event);
	return handled;
}

// @retail 0x22ec90
long c_class_1a2c81::v11()
{
	return get_screen()->v20();
}

// @retail 0x22ec9e
long c_class_1a2c81::v12()
{
	c_class_1473c9 *screen = get_screen();
	if (screen)
	{
		return screen->v21();
	}
	return 4;
}

// @retail 0x24c09d
void c_class_1474e8::v13()
{
	v7(child);
	function_24c610(child, (c_widget *)(void *)this);
}

#include "slot_handler.h"
static __forceinline long real_to_long(real value);

static __forceinline void draw_element_24bda2(s_sprite_element *element, long left, long top,
	short x, short y, real scale, real opacity, short_rectangle2d const *screen)
{
	real offset_x, offset_y;
	s_float_rect from, to;
	from.x0 = from.y0 = 0.0f;
	from.x1 = (real)element->width;
	from.y1 = (real)element->height;
	to.x0 = (real)left;
	to.y0 = (real)top;
	to.y1 = to.y0 - element->height;
	to.x1 = to.x0 + element->width;
	offset_y = (real)y;
	offset_x = (real)x;
	to.x0 += offset_x;
	to.y0 += offset_y;
	to.x1 += offset_x;
	to.y1 += offset_y;
	function_23618e(&to, scale, screen);
	opacity *= 255.0f;
	long alpha = real_to_long(opacity);
	function_235e5e(element, &from, &to, (alpha << 24) | 0xffffff, 0, 0);
}

// @retail 0x24bda2
void c_class_1474e8::v4(long a)
{
	short x;
	short y;
	s_bounds bounds;

	function_2363d4((short_rectangle2d const *)a, &x, &y);
	if (function_22f0ff((c_widget *)(void *)this))
	{
		return;
	}
	s_sprite_placement *placement = ui_definition_get_skin(get_skin_index());
	if (!placement)
	{
		return;
	}
	long tag_index = placement->tag_index;
	s_sprite_tag *tag = (s_sprite_tag *)g_4e3b44[tag_index & 0xffff].flags;
	real scale = get_depth();
	get_bounds((s_widget_bounds *)&bounds.a);
	if (tag_index == NONE)
	{
		return;
	}
	if (function_24c63e((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (value74 == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->main;
		if (tag->sprite)
		{
			draw_element_24bda2(element, placement->main_x + bounds.b, placement->main_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
	if (function_24c676((c_widget *)(void *)this))
	{
		real opacity = 1.0f;
		if (value76 == 0)
		{
			opacity = 0.5f;
		}
		s_sprite_element *element = &tag->sprite->second;
		if (element)
		{
			draw_element_24bda2(element, placement->second_x + bounds.b, placement->second_y + bounds.c, x, y, scale, opacity,
				(short_rectangle2d const *)a);
		}
	}
}

