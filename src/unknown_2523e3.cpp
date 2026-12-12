// @flags /O1 /Gr
/* UNKNOWN_2523E3.CPP: the screen where up to four users sign in (vtable
   0x45a490, screen 0x1e); its mode says what it signs them in for */

#include "unknown_11c920.h"
#if GAME_BUILD
#include "unknown_234c64.h"
#endif
#include <string.h>
#include "screen_widgets.h"
#include "unknown_234c64.h"
#include "unknown_19b510.h"
#include "unknown_19b516.h"
#include "unknown_24b5bc.h"
#include "globals.h"

long function_1480ff(long screen_id);

class c_4way_signin_screen : public c_class_1473c9
{
public:
	c_4way_signin_screen(long a, long b, word user_flags);

	/* A, B and start of the users signed in and not */
	virtual bool v10(s_widget_event *event);
	virtual void v3();
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	long mode;
};

struct s_player_profile { dword data[0x78]; };
struct s_widget_view_2b0a;
class c_class_2b0b5e;
bool controller_is_connected(short index);
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
long function_1249d0(short index);
long player_slot_iterate_next(long index);
void function_2b10a3(c_class_2b0b5e *widget, dword const *appearance, long type);
void function_2b0a14(s_widget_view_2b0a *widget, short index);
void function_22f042(s_widget_item *items, c_class_1a2c81 *widget, long count);

// score 49 (was 49): retail calls the item-array constructor iterator (0x20670 with the constructor 0x2b0149, 4, 0x74)
// where ours expands the constructor into a zeroing loop, and it forms the sign-in slot's address once and loads the slot
// flags twice where ours loads them once; the rest is the same code, shifted.
// M414 (11-18): placement construction of the four items in raw dword storage plus one shared slot
// reference reached 33 (retail's constructor-iterator call; the slot address then forms before the connected test
// and both predicates reuse one load, while retail reads the slot twice). NOT kept: raw storage + placement new only
// steers link-time inlining of the existing constructor (coordinator review); body back at 49.
// Automatic `s_widget_item items[4]` construction inlined the `flags = 0`
// constructor into a zeroing loop; retail calls the array-constructor
// Earlier 49 (was 55): retail calls the item-array constructor iterator, then loads the slot flags twice.
// Earlier: the `s_widget_item items[4]` construction differs. Ours inlines the
// the `s_widget_item items[4]` construction differs. Ours inlines the
// `flags = 0` constructor into a zeroing loop; retail calls the array-constructor
// helper 0x20670 with (constructor 0x2b0149, 4, 0x74, &items). Marking the
// constructor `__declspec(noinline)` gives 53, but the compiler still emits a
// per-element loop rather than the helper call. The helper choice is the front
// end's, not reachable from the constructor or array spelling.
// Aligned placement with a named pointer/result 236/236, direct placement 226.
// Direct placement matches the constructor call, controller slot and four movsd copies.
// NOT kept: one flag load is reused and shifts later offsets in the checker.
// Shared slot layout 49, ternary status 252, conditional appearance 252, short controller 237,
// full-width flag shifts 49. Direct placement with declared slot flags 226, split connection
// branch 113, mixed flag views 226. Typed profile copy with ordinary construction 247.
// end's decision for the automatic array forms tested there.
// Placement array construction and value initialization both emit the iterator but score 242. Empty
// initializer and array typedef 49 each; four constructor initializers 228; one constructor initializer
// 243; direct signed-in check for live 258; separate model names 49. Placement before controller
// initialization moves the first difference to the controller stack slot at +0x2a (236). Placement with
// appearance memcpy 243, or 237 with the controller initialized after the array. The latter emits a
// memcpy call where retail uses four movsd instructions.
// Placement trials: typed array construction 226; const sign-in slot reference 33 (kept, plain);
// native slot-head reference 33; sign-in state enum 243; connected-only state assignments 213;
// combined sign-in bits 248; pretested controller loop 226; disconnected defaults 116;
// aligned byte storage 216; connection-scoped slot reference 209; const slot pointer 33;
// nullable connected slot 234.
// Direct placement construction with the sign-in bit from the global slot 226,
// live from the global slot 226, separate live slot view 230, connected state
// updated to sign-in 247, shared admission test 245, false arm first 204,
// live assigned first on admission 203, and live under its final sign-in guard 230.
// NOT kept: the iterator prefix returns, but the flag-read block and score regress.
// Round 140 (m3 lane 12, fast; control 49): the four items as the member array of a new aggregate (implicit constructor)
// 256 and with an empty inline constructor 256 (the aggregate's constructor stays out of line and the iterator is called
// from it); diagnostic, `#pragma inline_depth(0)` around the array as main's 0x253339 has, 233 (791 B): the iterator call
// appears, so the loop is the inliner expanding the compiler's iterator (retail's file or build never expanded it), and
// the controller's zero store then sits ahead of the pushes (the controller is declared before the array; retail stores
// it after the call). The slot reads: a slot pointer declared after the connected flag for both tests 244 (the address
// forms before the connected test, one load); the two flags set by plain `if` statements 252 (two loads, but the address
// is formed twice and the flags materialise with `and al, 1`); the pointer formed inside a connected branch with nested
// tests 262 (one load). Retail: one address, formed after the connected test, and two loads.
// M3 lane 10 r121 (fast; control 49): the inlined iterator is a build-level cause, BLOCKED-BY 0x20670. The compiler's
// array-constructor iterator is one shared copy, taken from the first object in link order that needs it: here
// src/main_menu.cpp, built for size, and a size-built copy is inlined into this size-built function. Retail's copy sits at
// 0x20670 among speed-built code and every size-built screen calls it. Diagnostics (not kept): this file's flags with
// /Ob1 49; an array of a constructed type declared in a speed-built file that links ahead of src/main_menu.cpp makes that
// object supply the copy, and the plain `s_widget_item items[4]` then gives retail's call, 233 at 791 bytes (a
// speed-built supplier without SSE does the same; an SSE size-built supplier still inlines). Under that condition:
// `items` declared ahead of `controller` 226 (the controller's zero store then follows the call as in retail); both bits
// read through the shared slot type 226; the live bit as a signed bitfield 227; the signed-in flag address-taken 226;
// the slot through an inline accessor returning its address 226 (one load in all four). The slot's flags dword returned
// by value, as a 4-byte bitfield aggregate, from an inline accessor called at each read MATCHES (fast, and in a full
// check under the condition, which lost nothing): the two aggregate copies are not merged, so the address forms once and
// the dword is loaded twice. In the plain tree that source scores 247 (790 bytes: the iterator is still inlined and the
// second load shifts every later line), so the body stays as it was; the source is build/r121/held-252554.patch. Needed:
// the build takes the iterator's copy from a speed-built object (the user's decision, like a flags change).
// M3 lane 6 r202 (fast; control 49), re-measured on today's main: `items` declared ahead of `controller` 50; round 121's
// recipe (that order plus the slot flags dword returned by value from an inline accessor at each read) 247, the same
// without the declaration move 246. Diagnostic, restored: with an array-construction probe appended to a speed-built file
// that links ahead of the size-built supplier, the recipe MATCHES and without the declaration move scores 7 (the controller's
// zero store then sits ahead of the iterator call), so both parts are needed. Still BLOCKED-BY 0x20670 (build-level).
// Coordinator trial (Fable, 2026-11-19, full checks): linking the objects of src/unknown_0815e0.cpp and then src/team_balancing.cpp first (both
// Coordinator trial (Fable, 2026-11-19, full checks): linking the objects of unknown_0815e0.cpp and then team_balancing.cpp first (both
// speed-built, both use the iterator; either alone loses 0x54590) gives retail's iterator call, and with the accessor above
// 0x252554 matches (also 0x41640, 0 lost). Nine in-place forms of the two slot reads under that link order do not match.
// HELD: the accessor is a new steering helper (one caller, a struct copied by value), which is not kept even with a
// match, so the link-order change is not kept either. Needed: a form without a helper that loads the slot flags twice.
// @retail 0x252554
void c_4way_signin_screen::v3()
{
    set_user_flags(0xffff);
    long controller = 0;
    s_widget_item items[4];
    do
    {
        bool connected = controller_is_connected((short)controller);
        bool signed_in = connected && TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_54e8e0)[controller].signed_in);
        bool live = signed_in && TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_54e8e0)[controller].live);
        dword const *appearance = 0;
        s_player_profile profile;
        long profile_index;
        if (signed_in)
        {
            player_slot_get_profile(controller, &profile, &profile_index);
            appearance = &profile.data[0x46];
            s_widget_item *item = &items[controller];
            item->flags |= 2;
            for (long word_index = 0; word_index < 4; ++word_index)
                item->value48[word_index] = appearance[word_index];
            item->flags |= 1;
            item->value4 = (long)&profile.data[2];
        }
        long name, connection, warning, live0, live1, live2, model0, model1, active_bitmap, missing_bitmap;
        switch (controller)
        {
        case 0:
            name=2; connection=22; warning=3; live0=10; live1=11; live2=12;
            model0=0; model1=4; active_bitmap=3; missing_bitmap=7;
            break;
        case 1:
            name=4; connection=23; warning=5; live0=13; live1=14; live2=15;
            model0=1; model1=5; active_bitmap=4; missing_bitmap=8;
            break;
        case 2:
            name=6; connection=24; warning=7; live0=16; live1=17; live2=18;
            model0=2; model1=6; active_bitmap=5; missing_bitmap=9;
            break;
        default:
            name=8; connection=25; warning=9; live0=19; live1=20; live2=21;
            model0=3; model1=7; active_bitmap=6; missing_bitmap=10;
            break;
        }
        set_child_value6e(6, (short)name, signed_in);
        c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)find_child(6, (short)connection, false);
        if (text)
        {
            if (connected)
            {
                if (signed_in)
                    text->value6e = false;
                else
                {
                    text->value6e = true;
                    text->function_253b1a(0xf00028a);
                }
            }
            else
            {
                text->value6e = true;
                text->function_253b1a(0x1100028b);
            }
        }
        text = (c_text_widget_45a5e0 *)find_child(6, (short)warning, false);
        if (text)
        {
            if (signed_in)
            {
                text->value6e = true;
                text->function_253b1a(0x1300028c);
            }
            else
                text->value6e = false;
        }
        set_child_value6e(6, (short)live0, signed_in);
        set_child_value6e(6, (short)live1, live);
        set_child_value6e(6, (short)live2, live);
        c_class_1a2c81 *model = find_child(7, (short)model0, false);
        if (model)
            function_2b10a3((c_class_2b0b5e *)model, appearance, 0);
        model = find_child(7, (short)model1, false);
        if (model)
            function_2b10a3((c_class_2b0b5e *)model, appearance, 1);
        c_class_1a2c81 *bitmap = find_child(8, (short)active_bitmap, false);
        if (bitmap)
            bitmap->value6e = signed_in;
        bitmap = find_child(8, (short)missing_bitmap, false);
        if (bitmap)
        {
            bitmap->value6e = !signed_in;
            if (!signed_in)
            {
                short frame = function_1249d0((short)controller) > 1 ? (short)(connected != 0) : (short)(connected ? 2 : 0);
                function_2b0a14((s_widget_view_2b0a *)bitmap, frame);
            }
        }
        controller = player_slot_iterate_next(controller);
    } while (controller != NONE);
    function_22f042(items, this, 4);
    c_class_1a2c81::v3();
}

// @retail 0x2524cc
c_4way_signin_screen::c_4way_signin_screen(long a, long b, word user_flags) :
	c_class_1473c9(0x1e, a, b, user_flags),
	mode(1)
{
}

// @retail 0x2523e3
c_4way_signin_screen *signin_screen_new(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = new c_4way_signin_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	return screen;
}

// @retail 0x2524a8
c_class_1473c9 *__stdcall function_2524a8(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 0;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x25240c
c_class_1473c9 *__stdcall function_25240c(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 1;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x252433
c_class_1473c9 *__stdcall function_252433(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 2;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x25245a
c_class_1473c9 *__stdcall function_25245a(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 3;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x252481
c_class_1473c9 *__stdcall function_252481(s_screen_parameters *parameters)
{
	c_4way_signin_screen *screen = signin_screen_new(parameters);

	screen->mode = 4;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x252b2c
screen_load_proc c_4way_signin_screen::get_load_proc()
{
	switch (mode)
	{
	case 0:
		return function_2524a8;
	case 1:
		return function_25240c;
	case 2:
		return function_252433;
	case 3:
		return function_25245a;
	}
	return function_252481;
}

/* builds the screen; no user is signing in yet */
// @retail 0x2524f8
void c_4way_signin_screen::v18(void *parameters)
{
	volatile long definition_index = function_1480ff(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_class_1a2c81::v1();
	g_54d598.m1224 = NONE;
	g_54d598.m1220 = false;
}

c_class_1473c9 *__stdcall press_start_screen_open(s_screen_parameters *parameters);
short player_slot_count_active(void);
bool function_6c7e0();
void function_1905bf(long controller, bool flag);

/* back to the press start screen */
// @retail 0x252a32
bool __stdcall function_252a32(long controller)
{
	s_screen_parameters parameters;

	parameters.field_c = 0;
	function_149f49((s_message *)&parameters, 0, 0, (word)(1 << controller), 5, 4, (long)press_start_screen_open);
	parameters.load(&parameters);
	return true;
}

/* A signs the controller in; B asks whether to go back when no one is
   signed in */
// @retail 0x252a67
bool function_252a67(c_4way_signin_screen *screen, s_widget_event *event)
{
	long param = event->param;

	if (param == 0 || param == 12)
	{
		bool live = function_6c7e0() || screen->mode == 4;

		function_1905bf(event->controller_index, live);
	}
	else if ((param == 1 || param == 13) && player_slot_count_active() == 0)
	{
		dialog_choice_show(3, 0x7e, 4, (1 << event->controller_index), function_252a32, 0, 0);
	}
	return true;
}

bool window_manager_channel_in_use(long channel);
bool function_148044(long channel, long index, long value);
void __stdcall function_1483c3(long reason);
short function_1900ff(long controller);
bool function_199df9(bool offline, bool system_link);
void function_199a57(void);
void function_199a03(long mode);
void function_121100(long *value);
void function_148d42(long value);
bool function_19a76d(short index);
void __stdcall function_238f3f(long controller_index, void *message, unsigned __int64 value);
c_class_1473c9 *__stdcall function_2310b7(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_253185(s_screen_parameters *parameters);
#if !GAME_BUILD
extern bool g_54e7cc;
#endif

/* A goes on to what the screen signs the users in for; B leaves, or signs
   the user out */
// @retail 0x25286d
bool function_25286d(c_4way_signin_screen *screen, s_widget_event *event)
{
	bool result = true;
	long param = event->param;

	if (param == 0 || param == 12)
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		function_149f49((s_message *)&parameters, 0, 0, (word)(1 << event->controller_index), 5, 4, 0);
		switch (screen->mode)
		{
		case 0:
		{
			bool live = function_6c7e0();

			if (function_199df9(true, live))
			{
				long value;

				function_199a57();
				function_199a03(0);
				function_121100(&value);
				function_148d42(value);
				g_54e7cc = false;
				function_19a76d((short)value);
			}
			break;
		}
		case 1:
			if (function_199df9(true, false))
			{
				function_199a03(2);
			}
			break;
		case 2:
			parameters.load = function_253185;
			break;
		case 3:
			parameters.load = function_2310b7;
			break;
		case 4:
			if (function_6c7e0())
			{
				function_238f3f(event->controller_index, NULL, 0);
				screen->mode = 3;
			}
			else
			{
				dialog_ok_show(3, 0x7c, 4, (word)(1 << event->controller_index), 0, 0);
			}
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
	else if (param == 1 || param == 13)
	{
		if (player_slot_count_active() == 1)
		{
			if (!function_148044(5, 4, 0xba) && !function_148044(5, 4, 6))
			{
				function_1483c3(1);
			}
		}
		else
		{
			long controller = event->controller_index;

			if (function_1900ff(controller) > 0)
			{
				dialog_ok_show(3, 0x88, 4, (word)(1 << controller), 0, 0);
			}
			else
			{
				s_player_slot_profile *profile = player_slot_profile_get(controller);

				if (screen->mode == 4)
				{
					profile->callback = NULL;
					profile->sign_out();
				}
				else
				{
					profile->show_dialog(NULL, 0x30);
				}
			}
			screen->user_flags |= 1 << event->controller_index;
		}
	}
	else
	{
		result = false;
	}
	return result;
}

// @retail 0x252ad7
bool c_4way_signin_screen::v10(s_widget_event *event)
{
	if (!window_manager_channel_in_use(1))
	{
		bool handled;

		if (TEST_FIELD_BIT(((s_player_slot_sign_in_view *)g_54e8e0)[event->controller_index].signed_in))
		{
			if (event->type != 5)
			{
				return c_class_1473c9::v10(event);
			}
			handled = function_25286d(this, event);
		}
		else
		{
			if (event->type != 5)
			{
				return c_class_1473c9::v10(event);
			}
			handled = function_252a67(this, event);
		}
		if (handled)
		{
			return handled;
		}
		return c_class_1473c9::v10(event);
	}
	return true;
}
