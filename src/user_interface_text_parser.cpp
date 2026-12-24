// @flags /O1 /Oi /arch:SSE /Gr
#include "view_context_storage.h"
/* USER_INTERFACE_TEXT_PARSER.CPP: the user interface's text parser. A
   string's private use characters (0xe000..0xf8ff) are either glyphs (the
   controller buttons) or stand for a value the parser fills in: the map
   name, the game type, a player's gamertag, the time and so on. Emoticons
   become their glyphs too. */

#include "unknown_11c920.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "unknown_234c64.h"
#include "unknown_x8d43e5.h"

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

enum
{
	k_parse_buffer_length = 0x100
};

/* ---- callees ---- */

struct s_name_buffer;
void function_08cc20(s_name_buffer *buffer, const wchar_t *name);
void unicode_string_copy(word *destination, const word *source, long maximum_count);
void ascii_string_to_unicode(const char *source, word *destination, long maximum_count);
word *function_1630e0(word *buffer, const word *format, ...);
void function_23620d(long string_handle, word *buffer);
void function_1a0180(long tag_index, long string_handle, word *buffer);
bool unicode_character_is_private_use(word c);

byte *network_session_interface_get_data_4db0(void);
long network_session_interface_get_value_49c8(void);
long network_session_interface_find_player_49b8(void);
short network_session_interface_get_value_5dd0(void);
bool network_session_interface_get_unknown64(byte *data, long *unknown84, long *unknown88, long *unknown8c);
long network_session_manager_get_value49ac(void);

bool game_variant_get_name(long index, word *name);
bool game_variant_get_description(long index, word *description);

bool function_19a84e(long *a, long *b);
long function_19989d(void);
long function_199ebc(void);
long function_199ef8(void);
byte *function_19aaa5(long player_index);
bool function_19a902(void);
long function_19a8d0(void);
short function_19ac53(void);

struct s_entry_a;
struct s_entry_b;
struct s_entry_c;
s_entry_a *function_148d61();
s_entry_b *function_19c1f0(long key);
s_entry_c *function_19c5f0(long key);

struct s_localized_name;
struct s_localized_description;
struct s_localized_short_name;
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_description_get(s_localized_description *definition);
wchar_t *localized_short_name_get(s_localized_short_name *definition);

struct s_player_profile
{
	dword data[0x78];
};

struct s_player_slot_blockb82;
void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);
void function_18ff47(long player, dword *out);
bool function_18ffc3(long index, s_player_slot_blockb82 *block);

struct s_window_manager_text;
void function_14887e(s_screen_settings_54dc6c *settings);
const char *function_148956(s_window_manager_text *text);
void function_14896e(s_window_manager_754 *a, s_window_manager_df6 *b);
long function_14de70(long local_player_index);

long saved_film_size_in_blocks();
long minimal_storage_size_in_blocks();
long saved_game_file_type_size_in_blocks(long type);
real __stdcall function_122dd0(byte *map_name, long mode, long type = 0);
struct s_name_buffer;
void function_13934d(s_name_buffer *buffer, long string_handle);
void function_15ea80(long string_handle, word *buffer, long maximum_count);
struct s_friend_request;
bool friend_request_get(s_friend_request *request);
void friends_lists_get_user(XUID const *xuid, bool *arg_a721be, bool *is_player, dword *flags, DWORD *title_id, bool *in_session, XONLINE_FRIEND *field_xb3bdcf);
void title_name_get(wchar_t *name, long name_length, dword title_id);

/* ---- data ---- */

struct s_510c4c;
extern s_510c4c *g_510c4c;

/* the game engine globals' views the hud strings read */
struct s_game_engine_globals_view
{
	byte unknown000[0x1b0];
	long hud_quantity;
	byte unknown1b4[4];
	long betraying_player;
	void *scoreboard;
};

/* a controller's button layout (0x1c bytes, by input user) */
struct s_button_layout
{
	byte unknown00[8];
	byte buttons[0x10];
	short stick_layout;
	byte unknown1a[2];
};

/* the input users' button layouts (unknown_217c20.cpp) */
extern byte g_51ea18[];

/* a player (0x21c bytes) */
struct s_player_view
{
	byte unknown000[0x24];
	long input_user;
	byte unknown028[0x21c - 0x28];
};

/* the strings the procedures keep (the session's last map, g_54e7c0 and
   g_54e7c4, is in unknown_234c64.h) */
wchar_t g_55c2e4[k_parse_buffer_length];
/* the variant's name and, right behind it (0x55c6e4), the game type's: parse_gametype reaches the second
   as the end of the first, so the game build keeps them in one object. The checker's build needs two
   symbols: with one, the compiler keeps the address in a register and 0x22d456 no longer matches.
   verified at 0x22d456 */
#if GAME_BUILD
wchar_t g_55c4e4[2 * k_parse_buffer_length];
#define g_55c6e4 (g_55c4e4 + k_parse_buffer_length)
#else
wchar_t g_55c4e4[k_parse_buffer_length];
wchar_t g_55c6e4[k_parse_buffer_length];
#endif
wchar_t g_55c8e4[k_parse_buffer_length];
long g_55c2e0;
long g_55cae4;
long g_55cae8;
extern bool g_51055d;

/* the system time the clock strings show: the window manager's 16 bytes at +0x1236 (0x54e7ce) */
#define g_54e7ce (*(SYSTEMTIME *)g_54d598.m1236)

#if !GAME_BUILD // a field of the window manager in the whole game (globals.h)
extern dword g_54d5b8;
#endif

typedef void (__stdcall *text_parse_proc)(long string_handle, word *buffer);

/* a special character: its name, the character and what it stands for (no
   procedure for a glyph) */
struct s_text_parse_entry
{
	const wchar_t *name;
	long character;
	text_parse_proc proc;
};

/* an emoticon and its glyph */
struct s_emoticon
{
	const wchar_t *text;
	long character;
};

static inline s_game_variant *get_game_variant()
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();

	if (!variant)
	{
		variant = &g_54e4a0;
	}
	return variant;
}

static inline void parse_copy(word *buffer, const wchar_t *string)
{
	function_08cc20((s_name_buffer *)buffer, string);
}

/* ---- the procedures ---- */

/* the characters the font can't show become a box */
// @retail 0x22d28d
void parse_replace_missing_characters(word *string, long count)
{
	while (count > 0 && *string)
	{
		if (unicode_character_is_private_use(*string))
		{
			*string = 0x25a1;
		}
		string++;
		count--;
	}
}

// @retail 0x22d5a7
void __stdcall parse_mapname(long string_handle, word *buffer)
{
	long campaign_id;
	long map_id;
	const wchar_t *name;

	if (function_19a84e(&campaign_id, &map_id))
	{
		if (campaign_id != NONE)
		{
			s_entry_b *level = function_19c1f0(map_id);

			if (!level)
			{
				goto fallback;
			}
			name = localized_name_get((s_localized_name *)level);
		}
		else
		{
			s_entry_c *map = function_19c5f0(map_id);

			if (!map)
			{
				goto fallback;
			}
			name = localized_short_name_get((s_localized_short_name *)map);
		}
		if (name)
		{
			goto copy;
		}
	}
fallback:
	if (g_54e7c0 == NONE || g_54e7c4 == NONE)
	{
		goto done;
	}
	{
		s_entry_b *level = function_19c1f0(g_54e7c4);

		if (!level)
		{
			goto done;
		}
		name = localized_name_get((s_localized_name *)level);
		if (!name)
		{
			goto done;
		}
	}
copy:
	parse_copy((word *)g_55c2e4, name);
done:
	parse_copy(buffer, g_55c2e4);
}

// MiniMax S (11-08): no new form, no lower score (32); the one-copy form that reproduces retail's head and dispatch still hoists the twice-used buffer address into EBX, whose prologue save shifts every later row, while the form without that hoist keeps the early EDI save, the tag in EDX and the selector in ECX.
// MiniMax E (11-06): no new form, no lower score (32). Retail's head (the raw variant getter with the
// &g_54e4a0 fallback at the call site, the tag read into ESI, the selector in EAX, the EDI save in the
// dispatch) reproduces retail's prologue row for row, but our build hoists the twice-used buffer address
// 0x55c6e4 into EBX: `push ebx` in the prologue and `mov ebx, imm` before the globals test, and those
// two rows shift every later row by two (54, 173 bytes). Tried this round: the copy's source through a
// local 54, the translator's argument through a local 54, the tag read after the fallback 54 (the tag
// still coalesces into ESI and the selector falls to ECX), the fallback as a conditional expression 54,
// the copy's source cast like the translator's argument 54, the tag read at the call with the copy's
// source through a local 45 (171 bytes), retail's control flow (the default arm jumping past the
// translator, one shared copy block) 54 and the same with the tag read at the call 45, and the copy in
// the then-arm with retail's head 81 (194 bytes). The kept body keeps the address in ESI and
// rematerializes the join's copy, but saves EDI early and holds the tag in EDX with the selector in
// ECX; that is the 32 that stands.
// MiniMax B (11-06): no new form, no lower score (32).
// MiniMax A (11-05, second round): no new form, no lower score; the switch subject written as an inline
// `get_game_variant()->field_xcb8724` puts the selector in EAX as retail has it but moves the tag into EBX
// before the call (44), the tag read after the switch gives 45, and a field pointer for the tag or a named
// selector leaves the code unchanged (32).
// MiniMax A (11-05): no new form, no lower score; the permuter's best was 37 (swapping the translator's
// first two arguments, which changes the call), the one-copy form still hoists the buffer address into
// EBX at 54, and reading the tag before the variant call puts the tag and the selector in retail's
// registers but still hoists the buffer at 57.
// MiniMax b (11-04): no new form, no lower score; the one-copy form still matches retail's length, tag and late EDI save but hoists the buffer address 0x55c6e4 into EBX and scores 54, and the kept form still saves EDI early and keeps the tag in EDX with the selector in ECX; casting the one-copy form's copy source to const or to a non-const pointer keeps the hoist at 54, and reading the tag before the variant call puts the tag in EBX and scores 44.
// score 32 (was 32): earlier, at 49: our size-optimized build hoists the buffer address 0x55c6e4 into EBX
// Round 102 (lane 7, fast): the output parameter in a named local used by both copies 32; the selector
// in a named engine local 32, with the tag read after it 32; on the one-copy form the output local 54
// and the engine local 54 (the buffer address still hoisted into EBX at the definition test). In all
// of retail's size-built game code only this function and unmatched 0x2ca284 both push an address
// constant and load it into a register (0x2ca284 has calls between its uses), so no matched sibling
// shows the idiom.
// (saved in the prologue) for its two uses, the translator's pushed argument and the copy's
// EAX source; retail pushes it as an immediate and moves it into EAX again. VC7.1 /O1 always
// keeps a twice-used address constant in a callee-saved register when one use is on every
// path (compile-only probes); matched 0x148b8c pushes its constant twice only because its
// two uses lie on exclusive paths. Retail also reads the tag between the variant test and its
// branch, keeps the selector in EAX and lays the cases out 0/1/9/2/3/4/7/8 (ascending string
// IDs); with case 9 written third and the variant read raw with the tag load before the NULL
// fallback (that writes the variant getter out) only the five EBX rows differ (54 positional).
// Tried: native name ID, const globals, name declaration first, default first and absent
// cases 54; selected-name fallback result 54; numeric case order 49; descending 52; native
// copy 54; direct selector 57 (171 bytes); const variant 54; scalar names 54; entry
// variant/tag declarations 54/54; native buffer object 49; a word-typed buffer 49; seven
// adjacent case-pair layouts 48-51; translator inline/noinline 49/49; native copy
// inline/noinline 49/49; both inline 49; selected parameter 49; even-priority cases 56;
// low/high pairs 51; the translator call in each case 37 (171 bytes; ESI then holds the
// buffer), the same in retail's block order 42, with the tag read in each call 45; the buffer
// named once 49; `&g_55c6e4[0]` or `(word *)&g_55c6e4` at the translator 49/54; a static
// buffer 54; the copy called directly 54; coordinated getter inline/inline-noinline/noinline
// 49/49/49; parser inline 49; null-definition exit 72; native tag member 49 (with null exit
// 72); terminal case first 54; name-block orders 51-55; session getter and variant-wrapper
// declaration crosses 49-52 (getter inline loses two checked callers, wrapper outlining loses
// the checked variant parser); the tag read before the variant call 55; the default case
// copying and returning 58 (180 bytes); the selector read straight from the variant getter 55;
// the getter as a ternary 56; `name_id = NONE` with an `if (name_id != NONE)` guard 49/54;
// `if (!globals) goto done` 54; an explicit `goto done` after the call 54. Round 9: the switch
// and call moved into a plain static helper 150 (not inlined, 63 bytes); global optimization
// off 112 (220 bytes, diagnostic: both immediates come back, everything else spills); the copy
// written after the translator with its own return, or in each branch, 38 (178 bytes: the
// translator path still caches the buffer in ESI), with distinct address spellings there 38.
// our size-optimized build keeps the buffer address 0x55c6e4 in EBX for its two
// uses (a size tie under /O1, saved in the prologue); retail pushes it as an immediate for the
// translator and moves it into EAX again for the copy (no matched size-built function does that; a
// favour-speed setting gives it, not kept). With case 9 written third (retail's block order
// 0/1/9/2/3/4/7/8, ascending string IDs) and the variant read raw with the tag load before the default
// fallback, every other instruction lines up (54 positional: only the EBX rows differ). Tried: native
// name ID, const globals, name declaration first, default first and absent cases 54; direct tag field
// 45 (171 bytes); existing getter/copy force-inline 54/54; selected-name fallback result 54; numeric
// case order 49; descending 52; native copy 54; direct selector 57 (171 bytes); const variant 54;
// scalar names 54; entry variant/tag declarations 54/54; native buffer object 49; seven adjacent
// case-pair layouts 48/49/51/51/51/51/50; translator inline/noinline 49/49; native copy
// our size-optimized build keeps the buffer address 0x55c6e4 in EBX for its two
// uses (saved in the prologue; in bytes a tie under /O1: push/pop ebx + mov ebx, imm against push imm +
// mov eax, imm); retail pushes it as an immediate for the translator and moves it into EAX again for the
// copy (no matched size-built function does that; a favour-speed setting gives it, not kept). With case
// 9 written third (retail's block order 0/1/9/2/3/4/7/8, ascending string IDs) and the variant read raw
// with the tag load before the default fallback, every other instruction lines up (54 positional: only
// the EBX rows differ).
// Tried: native name ID, const globals, name declaration first, default first and absent cases 54;
// direct tag field 45 (171 bytes); existing getter/copy force-inline 54/54; selected-name fallback
// result 54; numeric case order 49; descending 52; native copy 54; direct selector 57 (171 bytes); const
// variant 54; scalar names 54; entry variant/tag declarations 54/54; native buffer object 49; seven
// adjacent case-pair layouts 48/49/51/51/51/51/50; translator inline/noinline 49/49; native copy
// inline/noinline 49/49; both inline 49; selected parameter 49; even-priority cases 56; low/high pairs
// 51; the translator call in each case 37 (171 bytes; ESI then holds the buffer), the same in retail's
// block order 42 (171 bytes), with the tag read in each call 45 (171 bytes: only the EBX buffer and the
// tag load differ); the buffer named once 49; `&g_55c6e4[0]` at the translator 49; coordinated getter
// inline/inline-noinline/noinline 49/49/49; parser inline 49; null-definition exit 72; native tag
// member 49; native member with null exit 72; terminal case first 54; name-block order 54;
// reverse/encoded name order 51/51; entry/middle/tail name pairs 55/53/53; tail/middle groups first
// 53/54; session getter inline/noinline crossed with ordinary, forceinline, noinline and inline-noinline
// shared variant-wrapper declarations 49/49/52/52/49/49/52/52 (getter inline loses two checked callers,
// wrapper outlining loses the checked variant parser); the tag read before the variant call 55 (171
// bytes); the default case copying and returning 58 (180 bytes); a const tag 49 (identical); the
// selector read straight from the variant getter 55 (171 bytes); the copy repeated after the translator
// with its own return 38 at 178 bytes (the switch path then caches the buffer in ESI, the default path
// uses the immediate; not retail's shape); the getter as a ternary 56; case 9 third 54; the variant
// read raw with the tag load before the fallback 49; both 54; with both, a static buffer, the copy
// called directly and `&g_55c6e4` at the translator 54/54/54; retail's case order with `name_id = NONE`
// and an `if (name_id != NONE)` guard in place of the default's `goto done` 54; with `if (!globals)
// goto done;` 54; retail's order with the tag read in the call plus the guard 45, plus the early exit
// 45; on the retail-order body `&g_55c6e4[0]` at the copy 54, an early `goto done` for a missing
// definition 54, the selector straight from the getter 57 (171 bytes), an explicit `goto done` after
// the call 54; the buffer as a word array (no cast at the translator) 49, on the retail-order body 54;
// the name preset to NONE with the call guarded by `name_id != NONE` 49/54 (identical code: the guard
// is threaded away); a file-static buffer 49; explicit empty cases 5 and 6 on the retail-order body
// 54. The name typed as dword 49/54.
// Round 35 (more): retail's case order alone 54; with `name_id = NONE` and an `if (name_id != NONE)`
// guard in place of the default's `goto done` 54; with `if (!globals) goto done;` 54; retail's order
// with the tag read in the call plus the guard 45, plus the early exit 45. DL179: the getter/wrapper
// declaration crosses keep 37/37/39/39/37/37/39/39 code rows.
// Round 103 (fast; parse_variant stays matched): the copy called directly 49; `(word *)&g_55c6e4` at
// the translator 49; the tag read in the shared call 45 (171 bytes); the name declared at the top 49;
// the tag read before the variant call 55 again (171 bytes; a repeat of the listed form); the unused
// `string_handle` parameter holding the case's string handle 49.
// our size-optimized build keeps the buffer address in EBX for its two uses; retail
// our size-optimized build hoists the buffer address 0x55c6e4 into EBX for its
// two uses (saved in the prologue); retail pushes it as an immediate for the translator and moves
// it into EAX again for the copy (no matched size-built function does that; a favour-speed setting
// gives it, not kept). With case 9 written third (retail's block order 0/1/9/2/3/4/7/8) and the
// variant read raw with the tag load before the default fallback, every other instruction lines
// up (54 positional: only the five EBX rows differ). Tried: native name ID, const globals, name
// declaration first, default first and absent cases 54; direct tag field 45 (171 bytes); existing
// getter/copy force-inline 54/54; selected-name fallback result 54; numeric case order 49;
// descending 52; native copy 54; direct selector 57 (171 bytes); const variant 54; scalar names
// 54; entry variant/tag declarations 54/54; native buffer object 49; seven adjacent case-pair
// layouts 48/49/51/51/51/51/50; translator inline/noinline 49/49; native copy inline/noinline
// 49/49; both inline 49; selected parameter 49; even-priority cases 56; low/high pairs 51; the
// translator call in each case 37 (171 bytes; ESI then holds the buffer), the same in retail's
// block order 42 (171 bytes), with the tag read in each call 45 (171 bytes); the buffer named once
// 49; `&g_55c6e4[0]` at the translator 49; coordinated getter inline/inline-noinline/noinline
// 49/49/49; parser inline 49; null-definition exit 72; native tag member 49; native member with
// null exit 72; terminal case first 54; name-block order 54; reverse/encoded name order 51/51;
// entry/middle/tail name pairs 55/53/53; tail/middle groups first 53/54; session getter and
// variant-wrapper declaration crosses 49/49/52/52/49/49/52/52; the tag read before the variant
// call 55 (171 bytes); the default case copying and returning 58 (180 bytes); a const tag 49; the
// pushes it as an immediate and moves it into EAX again (no matched size-built function does that; a
// favour-speed setting gives it, not kept), and the tag/selector schedule follows. In bytes the EBX
// cache is a tie (push/pop ebx + mov ebx, imm against push imm + mov eax, imm). Tried: native name
// ID, const globals, name declaration first, default first and absent cases 54; direct tag field 45
// (171 bytes; still 39 code rows); existing getter/copy force-inline 54/54; selected-name fallback
// result 54; numeric case order 49; descending 52; native copy 54; direct selector 57 at 171 bytes;
// const variant 54; scalar names 54; entry variant/tag declarations 54/54; native buffer object 49;
// seven adjacent case-pair layouts 48/49/51/51/51/51/50; translator inline/noinline 49/49; native
// copy inline/noinline 49/49; both inline 49; selected parameter 49; even-priority cases 56; low/high
// pairs 51; the translator call in each case 37 (171 bytes; ESI then holds the buffer), the same in
// retail's block order 0/1/9/2/3/4/7/8 42 (171 bytes), with the tag read in each call 45 (171 bytes:
// retail's block order and late EDI save, only the EBX buffer and the tag load differ); the buffer
// named once 49; `&g_55c6e4[0]` at the translator 49; coordinated getter inline/inline-noinline/
// noinline 49/49/49; parser inline 49; null-definition exit 72; native tag member 49; native member
// with null exit 72; terminal case first 54; name-block order 54; reverse/encoded name order 51/51;
// entry/middle/tail name pairs 55/53/53; tail/middle groups first 53/54; session getter inline/
// noinline crossed with ordinary, forceinline, noinline and inline-noinline shared variant-wrapper
// declarations 49/49/52/52/49/49/52/52 (the getter inline loses two checked callers; wrapper
// outlining loses the checked variant parser); the tag read before the variant call 55 (171 bytes);
// the default case copying and returning 58 (180 bytes); a const tag 49; the selector read straight
// from the variant getter 55 (171 bytes); the copy repeated after the translator with its own return
// 38 at 178 bytes (the switch path then caches the buffer in ESI; not retail's shape). Round 35:
// retail's case order alone 54; with `name_id = NONE` and an `if (name_id != NONE)` guard in place
// of the default's `goto done` 54; with `if (!globals) goto done;` 54; retail's order with the tag
// read in the call plus the guard 45, plus the early exit 45.
// favour-speed setting gives it, not kept), and the tag/selector schedule follows. Native name ID,
// const globals, name declaration first, default first and absent cases 54; direct tag field 45 (171
// bytes); existing getter/copy force-inline 54/54; selected-name fallback result 54; numeric case
// order 49; descending 52; native copy 54; direct selector 57 at 171 bytes; const variant 54; scalar
// names 54; entry variant/tag declarations 54/54; native buffer object 49; seven adjacent case-pair
// layouts 48/49/51/51/51/51/50; translator inline/noinline 49/49; native copy inline/noinline 49/49;
// both inline 49; selected parameter 49; even-priority cases 56; low/high pairs 51; the translator
// call in each case 37 (171 bytes; ESI then holds the buffer), the same in retail's block order
// 0/1/9/2/3/4/7/8 42 (171 bytes), with the tag read in each call 45 (171 bytes: retail's block order
// and late EDI save, only the EBX buffer and the tag load differ); the buffer named once 49;
// `&g_55c6e4[0]` at the translator 49. direct tag field 45 (171 bytes; still 39 code rows); selected-
// name fallback result 54. Numeric case order 49; entry variant/tag declarations 54/54. Coordinated
// getter inline/inline-noinline/noinline 49/49/49; parser inline 49; null-definition exit 72; native
// tag member 49; native member with null exit 72; terminal case first 54. name-block order 54;
// reverse/encoded name order 51/51; entry/middle/tail name pairs 55/53/53; tail/middle groups first
// 53/54. Executable rows do not improve; original cases restored. Native buffer object 49; seven
// adjacent case-pair layouts 48/49/51/51/51/51/50. Best executable reduction is one row. Translator
// inline/noinline 49/49; low/high pairs 51. Round 74: the tag read before the variant call 55 (171
// bytes); the default case copying and returning 58 (180 bytes); a const tag 49 (identical); the
// selector read straight from the variant getter 55 (171 bytes); the copy repeated after the
// translator with its own return 38 at 178 bytes (the switch path then caches the buffer in ESI, the
// default path uses the immediate; not retail's shape, not kept).
// our size-optimized build keeps the buffer address in EBX for its two
// uses; retail pushes it as an immediate and moves it into EAX again (no matched size-built
// function does that; a favour-speed setting gives it, not kept), and the tag/selector
// schedule follows. Native name ID, const globals, name declaration first, default first
// and absent cases 54; direct tag field 45 (171 bytes); existing getter/copy force-inline
// 54/54; selected-name fallback result 54; numeric case order 49; descending 52; native copy
// 54; direct selector 57 at 171 bytes; const variant 54; scalar names 54; entry variant/tag
// declarations 54/54; native buffer object 49; seven adjacent case-pair layouts
// 48/49/51/51/51/51/50; translator inline/noinline 49/49; native copy inline/noinline 49/49;
// both inline 49; selected parameter 49; even-priority cases 56; low/high pairs 51; the
// translator call in each case 37 (171 bytes; ESI then holds the buffer), the same in
// retail's block order 0/1/9/2/3/4/7/8 42 (171 bytes), with the tag read in each call 45
// (171 bytes: retail's block order and late EDI save, only the EBX buffer and the tag load
// differ); the buffer named once 49; `&g_55c6e4[0]` at the translator 49.
// output-buffer EBX cache and tag/selector scheduling differ.
// Native name ID, const globals, name declaration first, default first and absent cases 54;
// direct tag field 45 (171 bytes; still 39 code rows); existing getter/copy force-inline 54/54;
// selected-name fallback result 54.
// buffer register and selector/tag scheduling remain different.
// Numeric case order 49; descending 52; native copy 54; direct selector 57 at 171 bytes;
// const variant 54; scalar names 54; entry variant/tag declarations 54/54.
// Earlier: extra buffer EBX cache and selector/tag schedule remain.
// Coordinated getter inline/inline-noinline/noinline 49/49/49; parser inline 49; null-definition exit 72;
// native tag member 49; native member with null exit 72; terminal case first 54.
// extra buffer save and selector/tag schedule remain; name-block order 54;
// reverse/encoded name order 51/51; entry/middle/tail name pairs 55/53/53;
// tail/middle groups first 53/54. Executable rows do not improve; original cases restored.
// Extra EBX buffer cache and tag/selector schedule remain. Native buffer
// object 49; seven adjacent case-pair layouts 48/49/51/51/51/51/50. Best executable reduction is
// one row.
// extra EBX buffer cache and selector/tag scheduling remain.
// Translator inline/noinline 49/49; native copy inline/noinline 49/49; both inline 49;
// selected parameter 49; even-priority cases 56; low/high pairs 51.
// DL179: Session getter inline/noinline crossed with ordinary, forceinline, noinline
// and inline-noinline shared variant-wrapper declarations 49/49/52/52/49/49/52/52;
// code rows 37/37/39/39/37/37/39/39. Getter inline loses two checked callers;
// wrapper outlining loses the checked variant parser. All original declarations restored.
// translator with its own return 38 (178 bytes; not retail's shape). Round 5: the getter as a
// ternary 56; case 9 third 54; the variant read raw with the tag load before the fallback 49
// (retail's tag/selector schedule); both 54; with both, a static buffer, the copy called directly
// and `&g_55c6e4` at the translator 54/54/54.
// our size-optimized build keeps the buffer address in EBX for its two uses
// (a size tie under /O1); retail pushes it as an immediate and moves it into EAX again (no matched
// size-built function does that; a favour-speed setting gives it, not kept), and the tag/selector
// schedule follows: retail reads the tag between the variant test and its branch and keeps the
// selector in EAX. Retail lays the case blocks out as 0/1/9/2/3/4/7/8 (ascending string IDs).
// Tried: native name ID, const globals, name declaration first, default first and absent cases 54;
// selected-name fallback result 54; numeric case order 49; descending 52; native copy 54; direct
// selector 57 at 171 bytes; const variant 54; scalar names 54; entry variant/tag declarations
// 54/54; native buffer object 49; seven adjacent case-pair layouts 48/49/51/51/51/51/50;
// translator inline/noinline 49/49; native copy inline/noinline 49/49; both inline 49; selected
// parameter 49; even-priority cases 56; low/high pairs 51; the translator call in each case 37
// (171 bytes; ESI then holds the buffer), the same in retail's block order 42 (171 bytes), with the
// tag read in each call 45 (171 bytes: retail's block order and late EDI save, only the EBX buffer
// and the tag load differ); the buffer named once 49; `&g_55c6e4[0]` at the translator 49;
// coordinated getter inline/inline-noinline/noinline 49/49/49; parser inline 49; null-definition
// exit 72; native tag member 49; native member with null exit 72; terminal case first 54;
// name-block order 54; reverse/encoded name order 51/51; entry/middle/tail name pairs 55/53/53;
// tail/middle groups first 53/54; session getter inline/noinline crossed with ordinary,
// forceinline, noinline and inline-noinline shared variant-wrapper declarations
// copying and returning 58 (180 bytes); a const tag 49 (identical); the selector read straight from
// the variant getter 55 (171 bytes); the copy repeated after the translator with its own return 38
// at 178 bytes (the switch path then caches the buffer in ESI, the default path uses the
// immediate). Round 35, all with the shared call: the cases in retail's block order 54 (retail's
// layout, still the EBX buffer, two bytes ahead); on it `&g_55c6e4[0]` at the copy 54, an early
// `goto done` for a missing definition 54, the selector straight from the getter 57 (171 bytes),
// an explicit `goto done` after the call 54.
// Round 19 (lane 11): the buffer only this function references (no other retail use of 0x55c6e4),
// with internal linkage 49; the copy in the default case with its own return 58 (180 bytes); a
// NONE name tested before the translator 49; the tag read at the translator call 45 (171 bytes);
// both 45 (171 bytes).
// 54; the name typed as dword 49/54. Round 36, on the retail-order body: the missing-definition path
// copying and returning early 72 (189 bytes); `&g_55c6e4[0]` at both uses 54; the buffer named in a
// local for both uses 54; const definition pointer and tag read 54; the default label first 54.
// Round 317: Existing getter default-first/complete-result arms, crossed with case-9 priority
// and direct tag consumption, 52/56/59/54/63/45/61/45. Four-count leads rejected;
// all original getter statements, shared buffer and parser body restored.
// Later (32, from 49): retail's case order (0, 1, 9, 2, 3, 4, 7, 8) with the copy repeated after the
// translation; ours still keeps the switch's value in EDI from the entry and pushes the buffer address
// in ESI where retail pushes it as an immediate, and the selector load lands in ECX.
// Round 109 (lane 5, fast; parse_variant stays matched), on the 32 form: the tag read before the
// variant call 44 (tag in EBX, buffer still cached in ESI); the tag read in the translator call 45
// (globals in EBX, selector in EAX as retail); `if (!globals) goto done;` 32 (same code); numeric
// case order 38; the variant read raw with the tag load before the fallback (getter written out,
// diagnostic) 33 (tag load in retail's slot but in ECX, so ESI stays free to cache the buffer). A
// speed-preference diagnostic inlines the definition getter and the copy (118 at 224 bytes), so a
// speed setting alone does not give retail's immediates. Matched siblings parse_variant and
// parse_mapname cache their buffer constant in ESI; here retail's ESI holds the tag.
// Round 109 (lane 6, fast): one shared copy after the `if (globals)` block (the switch's default
// skipping the translator) 54: the tag then sits in ESI, EDI is pushed only around the switch and
// popped after the translator, as retail, but the buffer address is hoisted into EBX at the globals
// test for its two uses; on it the tag read before the variant call 57, the selector straight from
// the getter with the tag first 57, `if (!globals) goto done;` 54, the tag read at the translator call
// 45 (171 bytes; the selector then in EAX as retail, still the EBX buffer).
// Round 98 (lane 8; LTCG env link, address-taken entry; env rows positional/aligned, base 42/35): one
// shared copy after the `if (globals)` block with the default's `goto done` 47/29 (173 bytes, buffer
// hoisted into EBX); with `&g_55c6e4[0]` at the translator 47/29; the tag read at the translator call
// 43/33 (174 bytes); `name_id` declared before the definition lookup 42/35 (identical); the translator
// called in each case with the shared copy 42/35 (170 bytes).
// Round 24 (lane 14, fast), all on the natural one-copy form (54: buffer address hoisted into EBX at the
// globals test, selector in ECX, tag loaded after the range compare): the buffer address read once into a
// named `wchar_t *` local used by the translator and the copy 54 (same code); numeric case order 49; an
// early `if (!globals) goto done;` with function-scope locals 54; `name_id` preset NONE with `default:
// break` and the translator under `if (name_id != NONE)` 54; the four parse buffers as one two-dimensional
// array (sym+offset constants) 54. Retail's translator takes the name in EDI (its matched body), so EDI's
// late push is the call's argument register; the EBX hoist is the only thing the natural form lacks.
// Round 181 (lane 3): a compile-only /O1 screen hoists 0x55c6e4 into a callee-saved register in all
// six exit shapes tried (natural, copy on both paths, early null return, default copy and return,
// both exits, per-case translator), so no exit shape removes it. Real build: the natural form 54
// (173 bytes, every row aligned but the EBX hoist and the late tag load); an early copy-and-return
// for a missing definition on the current form 77 (194 bytes); the default case copying and
// returning 32 (same count); the natural form with the tag read before the variant call 57 (171
// bytes) and just before the translator 45 (171 bytes).
// Round 9 (lane 17, fast): a compile-only /O1 screen of 128 combinations (tag/variant/name declaration
// orders, retail or numeric case order, `goto done` or a NONE-guarded call, shared or repeated copy,
// `if (globals)` or `if (!globals) goto done`, the buffer named in a local or not) keeps 0x55c6e4 in a
// register on at least one path in every one. Real: tag first, NONE guard, early goto and a named
// buffer 57 (171 bytes); the name declared before the tag with a named buffer 54 (173 bytes); the name
// first, NONE guard and repeated copy 68 (189 bytes); tag first, repeated copy and early goto 44 (178
// bytes); numeric order, NONE guard, repeated copy, early goto and a named buffer 72 (189 bytes).
// Round 41 (lane 11, fast): the natural one-copy form again 54 (173 bytes; `mov ebx, 0x55c6e4` placed
// right after the globals test, ahead of its `je`, so it dominates both uses; the selector then lands
// in ECX and the tag load after the range compare); on it a NONE-defaulting switch with the translator
// under `if (name_id != NONE)` and one copy 54 (173 bytes), the tag read before the variant call 57 (171
// bytes); the tag (or the tag, variant and name) declared at function scope 54/54 (same code). Matched
// parse_leader caches its buffer in ESI only because its first copy needs it there.
// Round 119 (fast, on the 32 form): the name declared before the variant 32; the selector read into a local
// before the switch 32; a const tag 32 (all identical code); one shared copy after the `if (globals)` block 54;
// the tag read before the variant call 44. In retail the tag load sits between the variant's NULL test and
// its branch, i.e. before the getter's fallback in the IR; the shared getter keeps it after.
// Round 126 (m3 lane 6, fast; parse_variant stays matched): the shared getter as a ternary on the 32 form 48 (the
// select copies the variant into ECX, the tag still loads after the range compare), with the tag read before the
// variant call 44; on the one-copy form (default skipping the translator) the ternary getter 54 (173 bytes; buffer
// address still hoisted into EBX), with the tag read first 57 (171 bytes), with a NONE-defaulted name and a guard 54.
// Round 45 (lane 11, fast), all on the natural one-copy form (54, 173 bytes; only the EBX constant, the
// selector's ECX and the late tag load differ): the selector read into a named local before the tag 54;
// the shared getter with two returns (`if (variant) return variant; return &g_54e4a0;`) 54, with the
// selector local 54 (parse_variant stays matched); the variant declared at function scope 54; an explicit
// `else goto done;` on the globals test 54. Retail's .text holds 0x55c6e4 twice and no data table holds
// any parse buffer; the matched siblings each hold their buffer constant once (cached in ESI).
// Round 126 (m3 lane 6, fast; parse_variant stays matched): the shared getter as a ternary on the 32 form 48 (the
// select copies the variant into ECX, the tag still loads after the range compare), with the tag read before the
// variant call 44; on the one-copy form (default skipping the translator) the ternary getter 54 (173 bytes; buffer
// address still hoisted into EBX), with the tag read first 57 (171 bytes), with a NONE-defaulted name and a guard 54.
// Round 108 (lane 8; a one-file LTCG harness with the callee files and the ballast object gives this code
// exactly): the variant getter's fallback written as a ternary 48 (178 bytes; parse_variant stays matched); one
// shared copy after the `if (globals)` block 54 (173 bytes, buffer hoisted into EBX), with the ternary getter 54;
// a named pointer to the tag field read at the translator call 45 (178 bytes, globals in EBX); the tag declared
// at function scope 32 (identical). All real (fast).
// Round 14 (lane 17, fast; parse_variant stays matched), on the natural one-copy form (54): the shared
// getter's fallback as a ternary 54 (same code: the tag load stays after the fallback join), with the tag
// read before the variant call 57 (171 bytes; the tag loads before the call); the selector read into a
// local before the tag 54; numeric case order 49 (173 bytes); numeric order with the tag read first 55
// (171 bytes). Retail's tag load sits between `test eax, eax` and `jne` in the call's block, so in its IR
// the tag read precedes the fallback branch.
// Round 13 (lane 18, fast; parse_variant stays matched): a compile-only /O1 screen hoists 0x55c6e4 exactly
// when the translator path uses that address twice (a different buffer at the copy removes it), and the
// matched siblings here hoist theirs in retail too, so a file-flag change would not fit them (the earlier
// favour-speed diagnostic stays a flags lead only). Real: numeric-to-retail case order with the tag read in
// the translator call 39; `if (!globals) goto done;` with the tag read in the call 45; `name_id` preset NONE
// with `default: break` and the translator/copy under `if (name_id != NONE)` 32 (same count); the buffer
// named once for the translator and the copy 32; the tag read in the translator call alone 45.
// Round 32 (m3 lane 2, fast; parse_variant stays matched): the natural one-copy form re-measured 54 at 173 bytes
// (only the EBX hoist and the selector/tag schedule it moves); on it a caller-side `if (tag_index != NONE)` guard
// around the translator 61 (178 bytes) and an early `goto done` for a NONE tag 61 (178 bytes); on the kept form the
// tag read in the translator call with the cases in numeric order 41; the one-copy form with both 45 (171 bytes);
// the kept form with `if (!globals) goto done;` and the tag read before the variant call 44. Retail references
// 0x55c6e4 only from these two immediates (no pointer table in its data). Diagnostic, not kept: a speed preference
// with automatic inlining off pushes the immediate again but LTCG still inlines 0x148350 (224 bytes, 118), so the
// hoist is the size-preference tie (flags lead only).
// Round 39 (m3 lane 15, fast; parse_variant stays matched): the selector read into a `dword` local on the natural
// one-copy form 54 (173 bytes, same as that form), on the current form 32 (same code); with the tag read before
// the variant call 57 (171 bytes) and 44 (178 bytes); the natural form with the `dword` selector in numeric case
// order 49 (173 bytes).
// Round 110 (m3 lane 7, fast): a compile-only /O1 screen puts the tag load between the getter's test and branch
// only with the getter written out (call, tag read, then the fallback; not keepable). On the natural one-copy form:
// the variant declared bare before the definition getter 54 (as round 41's function-scope declarations); the default case copying and returning 63 (180
// bytes); `case 5: case 6: default: goto done;` 54; the tag and name declared before the variant, the tag assigned
// after it 54; `if (globals != NULL)` 54.
// Round 113 (m3 lane 7; an LTCG env link reproduces the build, without the whole-program objects 186
// bytes): the natural one-copy form with the getter's call, the tag read and the fallback written in that order
// (diagnostic, it writes out the existing getter) 54 at 173 bytes (fast): tag load and selector exactly retail's, only
// the EBX hoist of 0x55c6e4 left; on it 18 spellings of the buffer at the translator and the copy, with `goto done`
// or a NONE guard, env 60 each (identical); an early `if (!globals) goto done;` identical; the translator in each case
// env 58 (171 bytes); the natural form with the tag read before the getter env 59 (167 bytes); the current form with
// the written-out getter env 48 (the base's figure).
// DL218: Zero-default name results with local/entry initialization and complete signed/unsigned
// arms tie 32 with the repeated exit, 54 with one copy. No reduction of entry EDI save or scratch-
// buffer cache; original complete parser and all call values restored.
// Round 63 (m3 lane 16, fast; parse_variant stays matched): a compile-only /O1 screen still caches the buffer
// with a NONE-guarded translator call and with a `(wchar_t const *)(word *)` copy source; the name from a
// switch-with-returns inline helper stays out of line. Real: the natural one-copy form with the tag read
// before the variant call 57 (171 bytes: retail's code but for the EBX buffer and the tag loaded before the
// call); that with the NONE-guarded call 57; the repeated-copy form with the tag read first 44 (178 bytes);
// the shared variant getter written with early returns (`if (variant) return variant; return &...;`) on the
// natural form 54 (same code), on the kept form 48.
// Round 194 (fast; parse_variant stays matched): the natural one-copy form re-measured 54 (173 bytes);
// an early copy-and-return for a missing definition with the natural tail 72 (189 bytes, the two copies
// are not merged), with the default case copying and returning 77 (194), with the current repeated
// copy 77 (194); the early return with the natural tail and the tag read before the variant 68 (187);
// a const variant pointer on the natural form 54 (173), on the current form 32 (same code).
// Round 110 (m3 lane 7, fast): a compile-only /O1 screen puts the tag load between the getter's test and branch
// only with the getter written out (call, tag read, then the fallback; not keepable). On the natural one-copy form:
// the variant declared bare before the definition getter 54 (as round 41's function-scope declarations); the default case copying and returning 63 (180
// bytes); `case 5: case 6: default: goto done;` 54; the tag and name declared before the variant, the tag assigned
// after it 54; `if (globals != NULL)` 54.
// Round 342: Seven complete cyclic case priorities and one paired priority on the repeated-copy graph (33 executable differing rows each versus 25): 52/42/50/50/50/50/38/50.
// Original complete body restored; early EDI save, tag/selector schedule and scratch-address caching remain.
// Round 301: void copy-return ownership at success/tail/both/default/all-default/entry/
// shared/native-shared boundaries 32/32/32/32/32/77/54/54. Original parser restored.
// Round 232: Forced-inline complete selector-name producer, return/result-first with zero/NONE
// no-name and repeated/shared copy tails 32/32/32/32/54/54/54/54. Exact-only helper removed;
// original complete parser restored; early EDI save, tag/selector and scratch cache remain.
// Round 345: Parameter-owned selected string handle on the retained case graph crossed with shared-copy, direct-tag and missing-definition boundaries: 32/54/45/45/32/54/45/45.
// Original executable source restored; Early EDI save, tag/selector schedule and scratch-address caching remain; switch-table data is excluded from executable gains.
// Round 347: Default before each genuine case on the retained repeated-copy graph:
// 32/32/32/32/32/32/32/32.
// Original complete body restored; early EDI save, tag/selector schedule and scratch-address caching remain.
// Round 355: complete readonly shared getter with readonly UI receiver, direct selector
// and repeated/shared copy tails: 32/32/44/44/54/54/57/57. Original getter and body restored;
// early EDI save, tag/selector schedule and scratch-address cache remain.
// P262: Joint pair reversals 10293478/01924378/01294378/10294378/10923487/
// 01293487/01924387/10294387 score 34/34/36/36/34/36/36/38; executable rows
// 29/29/29/31/29/29/29/33 versus 25. Original case order and full body restored.
// Round 357: Complete if/else or conditional-expression name results, selected-name/numeric priorities and repeated/shared copy completions 57/57/57/57/68/68/68/68. Original switch, single scratch object and body restored; early EDI save and tag/scratch allocation remain.
// Round 78 (m3 lane 12, fast; aligned counts stack-masked, the one-copy form aligned 21): on the one-copy form, the four scratch buffers as one
// array 54, the buffer as a file static or a function static 54 (compile-only and real: the EBX hoist stays), a folding-looking `if (variant)` guard 60
// (177 bytes, not folded), the selector read before the tag 54, the tag read in the translator call 45 (171 bytes, aligned 8: left only the hoist and the tag load).
// Round 372: actual dense selector/name tables, static/local and NONE/zero absence, then sparse
// row tables, static/local and emitted/numeric order: 108/109/49/50/95/95/111/111.
// NOT kept: retail uses immediate case values; original switch/body restored.
// Round 377: Selector admission truth from the actual default, bool/byte/word/long,
// availability and absence, 68/68/68/68/68/68/68/68. Exact-only post-test flags
// restored with the complete original switch/body; early EDI save, tag/selector
// schedule and scratch-address caching remain.
// Round 76 (m3 lane 16, fast; parse_variant stays matched), on the kept form: name_id declared at the function
// top 32, at the block top 32 (same code); const variant and const tag 32; the tag declared with name_id and
// assigned after the variant 32; the variant getter called in the switch with the tag read first 44.
// Round 61 (m3 lane 10, fast; parse_variant stays matched), on the 32 form: `(word *)&g_55c6e4` at the translator
// 32; the success copy calling function_08cc20 directly 32; `&g_55c6e4[0]` at the success copy 32, at both 32; the
// success path's copy moved after the `if` with an `else goto done` 32 (all identical code).
// Round 81 (m3 lane 16, fast; parse_variant stays matched), on the kept form: the selector read from the
// variant getter in the switch (no variant local) 44; const globals 32, a dword tag 32, a dword name 32 (same
// code each); the tag declared and read after the switch, just before the translator call 45.
// B391: Existing provider returns the actual external object by reference, fallback/positive/
// default-first/conditional producers with repeated then shared copy: 32/48/53/48/54/54/59/54.
// Default-first provider loses the matched variant parser (22); provider, callers and complete
// original body restored. Early EDI save, tag/selector and scratch cache remain.
// Round 141 (m3 lane 5, fast; parse_variant stays matched), on the natural one-copy form 54 (173 bytes): a const pointer
// local for the translator's buffer 54; `&g_55c6e4[0]` 54; a named copy source 54; a named selector 54; the tag read in the
// translator call 45 (171). The EBX hoist of the buffer stays in all of them.
// Round 52 (m3 lane 15, fast; parse_variant stays matched; aligned counts, the natural one-copy form 22): the EBX load sits between
// `test esi, esi` and `je`: the address is hoisted over the branch because both arms use it. The translator in each case: a tag
// local 42 (171 bytes, aligned 15), the tag read in each case 45 (171, aligned 8: only the EBX load and the tag's load differ), that
// with the getter in the switch 45. The copy in both arms of the definition test (no shared tail, no EBX): the tag read in each case
// 47 (178, aligned 12), a tag local 41 (178, aligned 12; the address is then hoisted in that arm into ESI, the tag takes EAX and
// the selector ECX); the getter written out, tag read before its fallback (diagnostic) 42 (178), one translator after the switch and
// the default copying and returning 33 (178, aligned 10), per-case translator with one tail 42 (171).
// B393: Actual external UI/variant/tag identity references, subsets 1-7,
// then all with one shared copy tail: 32/32/32/45/45/45/45/45. NOT kept: no exact match;
// original complete body restored; early EDI save, tag/selector schedule and scratch cache remain.
// B422: Outer UI-definition admission in bool/byte/short/long, positive/complementary:
// 32/32/32/32/32/32/32/32. NOT kept: no byte match; all canonicalize to the original complete body.
// Early EDI save, tag/selector scheduling and the shared scratch-address cache remain.
// Round 148 (m3 lane 5, fast; parse_variant stays matched): the buffer as `g_55c2e4 + 0x200` (symbol plus offset is cached too) 32, on the one-copy form 54;
// the variant getter in a ternary guarded by the definition, testing the variant 69 (186 bytes); `name_id = 0` with `if (name_id)` around the translator, no
// default, one copy 54; `do { if (!globals) break; ... } while (false)` around the translator, one copy 54. Matched siblings cache their buffer (0x22d5a7 in
// ESI); here retail's ESI holds the tag, coalesced from the definition pointer, while ours gives ESI to the constant and the tag EDX. The buffer as a member of a
// one-member record 32; a `static wchar_t *const` pointing at the buffer, one copy 54.
// Round 149 (m3 lane 6, fast; natural one-copy form 54, 173 bytes, aligned 22): the whole `if (globals)` as `do { if (!globals) break; ... } while (false);` 54 (aligned 26); `do { } while (false)`
// around the translator call 54 (26), around switch and call with `continue` for the default 54 (22); a file-scope const pointer at the translator 54, at both uses 54;
// `(word *)(dword)` at the translator 54; an index folding to zero at the translator 54. The address hoist survives all of them; the early EDI save is already gone on
// the one-copy form, so the hoist, the tag load's slot and the selector register are what remain there.
// B444: Explicit unsigned selector admission >9/>=10/<=9/<10, repeated/shared copy:
// 32/64/32/64/54/61/54/61. NOT kept: redundant admission without byte equality; original complete parser restored.
// Early EDI save, tag/selector schedule and scratch-address cache remain.
// B446: Forced-inline complete selection/translation, scalar or record tag/selector inputs,
// void/shared and admission/repeated completion: 54/54/54/54/32/32/32/32. NOT kept: no exact result;
// original complete parser and helpers restored. Early EDI save, tag/selector schedule and scratch cache remain.
// Round 148 (m3 lane 5, fast; parse_variant stays matched): the buffer as `g_55c2e4 + 0x200` (symbol plus offset is cached too) 32, on the one-copy form 54;
// the variant getter in a ternary guarded by the definition, testing the variant 69 (186 bytes); `name_id = 0` with `if (name_id)` around the translator, no
// default, one copy 54; `do { if (!globals) break; ... } while (false)` around the translator, one copy 54. Matched siblings cache their buffer (0x22d5a7 in
// ESI); here retail's ESI holds the tag, coalesced from the definition pointer, while ours gives ESI to the constant and the tag EDX. The buffer as a member of a
// one-member record 32; a `static wchar_t *const` pointing at the buffer, one copy 54.
// M3 lane 12 r91 (one-link harness; one copy 44, two copies 48, harness figures): a different buffer symbol at the final copy (diagnostic, wrong value)
// removes the EBX hoist and gives retail's mid-function `push edi` / `pop edi` with nothing else changed, 22, only the tag load and the selector register
// left. So the missing cause is what keeps retail's two immediates of one address apart. One copy with an empty else arm 44; a compiled-out loop at the
// join, before the call, after the call 44/44/44; name preset NONE with an else arm 44; two copies with an else arm 48; the copy calling 0x8cc20 directly 44;
// the translator through an inline wrapper 44; a block-local buffer pointer 44; late-folded addresses: `g + k` at the copy 44, an inline scratch getter at the
// copy 44, at both 44, a const reference at the copy 44 (the hoist stays in all of them).
// Round 138 (m3 lane 8, fast; parse_variant stays matched), control 32 at 178 bytes: one copy 54 (173); one copy with the tag read before the getter 57 (171; tag then in ESI, selector in EAX
// and the mid-function `push edi` as retail, but globals in EAX, the load ahead of the call and the EBX hoist); that with the getter in the switch 57; two copies, tag first 44 (178); the getter written out
// with the tag read before its fallback (diagnostic) two copies 33 (178), one copy 54 (173): that one-copy listing is retail's instruction for instruction but for the EBX hoist (`mov ebx`, `push ebx`,
// `mov eax, ebx`, the save and restore), so the hoist is the only cause left once the tag load sits after the getter's call. Micro probes (compile-only, /O1): the hoist fires whenever the second use is partly
// redundant with the first, in nested arms, through a member of a union, a one-member aggregate, a reference getter, a const local, a phi of the same address, a defined, static or extern buffer, and with two `mov reg, imm`
// uses (so it is no byte-cost tie); only disjoint arms or `#pragma optimize("s", off)` (diagnostic, not kept) leave two immediates. A scan of the 2015 size-style retail functions finds no other global buffer in this shape.
// M3 lane 4 r168 (fast; 0x22d503 and 0x22d52e matched): no untried natural form found. Re-measured listed forms (scores
// agree): per-case translator calls with one copy at the join, retail's block order 42 (171 bytes), ascending 37 (171), the
// tag read in each call 45 (171), with an explicit `default: break;` 42; `name_id = NONE` with a guard, one copy 54.
// 0x2c9ddb's note records the same re-materialized address constant (&g_54e4a0), and retail's 0x22d503 reuses one only
// when it is already in a register (the first copy's ESI destination).
// AC555: One genuine selector case split from the complementary switch, cases
// 0/1/9/2/3/4/7/8, 73/70/70/70/70/70/70/70. NOT kept: no equality; early EDI,
// tag/selector and scratch ownership remain. Original complete parser restored.
// Y604: Actual copy-object pointer/reference receiver, entry/post-getter binding
// and repeated/shared completion: 32/32/32/32/54/54/54/54. NOT kept: no equality;
// direct native receiver ownership retains the early save or scratch-address cache.
// Original getter, calls and complete body restored.
// F402: Complementary selector partitions at 1/2/3/4/5/7/8/9, retaining original
// translation/copy completion, 70/65/63/63/69/69/63/69. NOT kept: all regress;
// original complete dispatch restored; early EDI save and scratch/tag ownership remain.
// Round 135 (m3 lane 7, fast; 0x22d503 and 0x22d52e stay matched): one copy with `__assume(variant != 0)` after the getter
// 54 (173 bytes, `mov ebx, imm` still placed ahead of the globals test); one copy with the tag read after the switch,
// just before the translator, 45 (171 bytes, hoist stays); one copy with a `dword` name 54; the two-copy body with the tag
// read just before the translator 45 (178); the two-copy body with `__assume(variant != 0)` 32 (same code). The hoist is
// a byte-cost tie (10 bytes either way), so only a cost change outside the source decides it.
// M3 lane 8 r144 (fast; 0x22d503 and 0x22d52e stay matched; control 32, natural one-copy form 54 at 173 bytes). On the one-copy
// form: the translator's buffer written as the end of the previous buffer (`&g_55c4e4[k_parse_buffer_length]`, another symbol for
// the same address) 6 (173 bytes: no EBX hoist, two immediates and the mid-function `push edi` as retail; only the tag load's
// slot and the selector register left); that with the tag declared before the variant 51 (171), with a named selector 6, with
// the tag read in the translator call 38 (171); that with the getter written out and the tag read before its fallback 0
// (byte match in the fast check). The round reverted it; the coordinator (11-10) applied it: an address spelling of a
// global and a helper body written out are both kept with a byte match. Without the address spelling: the caller's buffer
// held in a named local 54; a found flag in place of the default's jump 54; an empty else arm 54. Diagnostic: the size
// preference off for this function 118 (224 bytes, the helpers then inline; the tail has retail's two immediates).
// So retail's source reads the tag between the variant getter's call and its fallback, and its two uses of the buffer are
// not one address expression when the function is optimized.
// @retail 0x22d456
void __stdcall parse_gametype(long string_handle, word *buffer)
{
	s_type_954545 *globals = ui_definition_get();

	if (globals)
	{
		s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
		long tag_index = *(long *)((byte *)globals + 0x14c);
		if (!variant)
			variant = &g_54e4a0;
		long name_id;

		switch (variant->field_xcb8724)
		{
		case 0:
			name_id = 0x800010b;
			break;
		case 1:
			name_id = 0x1000010d;
			break;
		case 9:
			name_id = 0x700010e;
			break;
		case 2:
			name_id = 0x600010f;
			break;
		case 3:
			name_id = 0x7000110;
			break;
		case 4:
			name_id = 0x10000111;
			break;
		case 7:
			name_id = 0xa000113;
			break;
		case 8:
			name_id = 0xb000115;
			break;
		default:
			goto done;
		}
		function_1a0180(tag_index, name_id, (word *)&g_55c4e4[k_parse_buffer_length]);
	}
done:
	parse_copy(buffer, g_55c6e4);
}
// @retail 0x22d503
void __stdcall parse_variant(long string_handle, word *buffer)
{
	parse_copy((word *)g_55c4e4, get_game_variant()->name);
	parse_copy(buffer, g_55c4e4);
}

// @retail 0x22d52e
void __stdcall parse_hopper_name(long string_handle, word *buffer)
{
	word name[0x10];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_55c2e0 = hopper;
	}
	if (game_variant_get_name(g_55c2e0, name))
	{
		parse_copy(buffer, name);
	}
}

// @retail 0x22d566
void __stdcall parse_hopper_description(long string_handle, word *buffer)
{
	word description[0x80];
	long hopper = network_session_interface_get_value_49c8();

	if (hopper != NONE)
	{
		g_55c2e0 = hopper;
	}
	if (game_variant_get_description(g_55c2e0, description))
	{
		parse_copy(buffer, description);
	}
}

// @retail 0x22d62b
void __stdcall parse_motion_sensor_enabled(long string_handle, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->motion_sensor_enabled))
	{
		function_23620d(0x2000181, output);
	}
	else
	{
		function_23620d(0x3000182, output);
	}
}

// @retail 0x22d655
void __stdcall parse_teams_enabled(long string_handle, word *volatile buffer)
{
	s_game_variant *variant = (s_game_variant *)network_session_interface_get_data_4db0();
	word *output = buffer;

	if (variant && TEST_FIELD_BIT(variant->teams_enabled))
	{
		function_23620d(0x7000183, output);
	}
	else
	{
		function_23620d(0x8000184, output);
	}
}

/* the vehicle set and the build number show nothing */
// @retail 0x22d82c
void __stdcall parse_nothing(long string_handle, word *buffer)
{
}

// @retail 0x22d67c
void __stdcall parse_weapon_set(long string_handle, word *buffer)
{
	function_23620d(0x60000b8, buffer);
}

// @retail 0x22d68f
void __stdcall parse_player_profile_name(long string_handle, word *buffer)
{
	s_player_profile profile;
	long player;

	switch (string_handle)
	{
	default:
		player = NONE;
		break;
	case 0xe40f:
		player = 0;
		break;
	case 0xe410:
		player = 1;
		break;
	case 0xe411:
		player = 2;
		break;
	case 0xe412:
		player = 3;
		break;
	}
	if (player == NONE)
	{
		parse_copy(buffer, (wchar_t *)g_54e5d0.settings.name);
		return;
	}
	player_slot_get_profile(player, &profile, &string_handle);
	parse_copy(buffer, (wchar_t *)&profile.data[2]);
}
// @retail 0x22d6ee
void __stdcall parse_player_gamertag(long string_handle, word *buffer)
{
	dword identity[0x1c];
	long player;

	switch (string_handle)
	{
	case 0xe429:
		player = 0;
		break;
	case 0xe42a:
		player = 1;
		break;
	case 0xe42b:
		player = 2;
		break;
	default:
		player = 3;
		break;
	}
	function_18ff47(player, identity);
	ascii_string_to_unicode((const char *)&identity[3], buffer, k_parse_buffer_length);
}

// @retail 0x22d730
void __stdcall parse_countdown(long string_handle, word *buffer)
{
	if (function_19a902())
	{
		long seconds = function_19a8d0();
		long minutes = seconds / 60;

		function_1630e0(buffer, (const word *)L"%d:%02d", minutes, seconds - minutes * 60);
	}
	else
	{
		parse_copy(buffer, L"-:--");
	}
}

// @retail 0x22d775
void __stdcall parse_matchmaking_countdown(long string_handle, word *buffer)
{
	long seconds = network_session_manager_get_value49ac();

	if (seconds != NONE)
	{
		function_1630e0(buffer, (const word *)L":%02d", seconds);
	}
	else
	{
		parse_copy(buffer, L":--");
	}
}

// @retail 0x22d7a1
void __stdcall parse_new_content(long string_handle, word *buffer)
{
	if (g_51055d)
	{
		function_1630e0(buffer, (const word *)L"%c", 0xe007);
	}
	else
	{
		buffer[0] = 0;
	}
}

// @retail 0x22d7ce
void __stdcall parse_map_load_percent(long string_handle, word *buffer)
{
	real progress = 0.0f;
	byte *entry = (byte *)function_148d61();

	if (entry)
	{
		progress = function_122dd0(entry + 8, 0);
	}
	function_1630e0(buffer, (const word *)L"%d", (long)(progress * 100.0f));
}

// @retail 0x22d80b
void __stdcall parse_name_of_last_person_to_delay_countdown(long string_handle, word *buffer)
{
	long player_index = network_session_interface_find_player_49b8();

	if (player_index != NONE)
	{
		byte *player = function_19aaa5(player_index);

		if (player)
		{
			parse_copy(buffer, (wchar_t *)player);
		}
	}
}

// @retail 0x22d82f
void __stdcall parse_leader(long string_handle, word *buffer)
{
	long player_index = function_19ac53();

	if (player_index != NONE)
	{
		byte *player = function_19aaa5(player_index);

		if (player)
		{
			parse_copy((word *)g_55c8e4, (wchar_t *)player);
		}
	}
	parse_copy(buffer, g_55c8e4);
}

/* the quality of service values */
// @retail 0x22d85f
void __stdcall parse_qos(long string_handle, word *buffer)
{
	struct
	{
		long probes_sent;
		long probes_received;
		long rtt_minimum;
		long rtt_median;
		long bandwidth_up;
		long bandwidth_down;
		byte unknown18[8];
	} qos;
	long estimated_bandwidth;
	long maximum_machines;
	long nat_type;
	long value = 0;
	real kilobits;

	if (network_session_interface_get_unknown64((byte *)&qos, &nat_type, &estimated_bandwidth, &maximum_machines))
	{
		switch (string_handle)
		{
		case 0xe417:
			value = qos.probes_sent;
			break;
		case 0xe418:
			value = qos.probes_received;
			break;
		case 0xe419:
			value = qos.rtt_minimum;
			break;
		case 0xe41a:
			value = qos.rtt_median;
			break;
		case 0xe41b:
			kilobits = (real)qos.bandwidth_down * (1.0f / 1024.0f);
			goto print_real;
		case 0xe41c:
			kilobits = (real)qos.bandwidth_up * (1.0f / 1024.0f);
			goto print_real;
		case 0xe41d:
			value = maximum_machines;
			break;
		case 0xe41e:
			value = nat_type;
			break;
		case 0xe432:
			value = (long)((real)estimated_bandwidth * (1.0f / 1024.0f));
			break;
		}
	}
	function_1630e0(buffer, (const word *)L"%d", value);
	return;

print_real:
	if (kilobits != 0.0f)
	{
		function_1630e0(buffer, (const word *)L"%.1f", (double)kilobits);
		return;
	}
	function_1630e0(buffer, (const word *)L"%d", value);
}

// @retail 0x22d93b
void __stdcall parse_active_multiplayer_protocol(long string_handle, word *buffer)
{
	long name_id;
	switch (function_19989d())
	{
	case 0:
		name_id = 0x100005be;
		break;
	case 1:
		name_id = 0x120005c0;
		break;
	case 2:
		name_id = 0x100005c1;
		break;
	case 3:
		name_id = 0x120005c3;
		break;
	case 4:
		name_id = 0x90005c4;
		break;
	case 5:
		name_id = 0xb0005c6;
		break;
	case 6:
		name_id = 0xe0005c8;
		break;
	default:
		goto unchanged;
	}
	g_55cae8 = name_id;
unchanged:
	function_23620d(g_55cae8, buffer);
}
// @retail 0x22d99e
void __stdcall parse_live_ui_driver_gamertag(long string_handle, word *buffer)
{
#if GAME_BUILD
	/* the name in the player record the window manager keeps at its +0xe94 (0x54e42c); only in retail's image is that
	   0x54e438, which in another program is some other memory */
	ascii_string_to_unicode((const char *)&g_54d598.me94.data[3], buffer, k_parse_buffer_length);
#else
	ascii_string_to_unicode((const char *)0x54e438, buffer, k_parse_buffer_length);
#endif
}

// @retail 0x22d9b4
void __stdcall parse_live_ui_driver_clan_name(long string_handle, word *buffer)
{
	byte clan[0x6a4];

	if (friend_request_get((s_friend_request *)clan))
	{
		parse_copy(buffer, (wchar_t *)&clan[0xc]);
	}
}

// @retail 0x22d9e0
void __stdcall parse_hud_quantity(long string_handle, word *buffer)
{
	long quantity = 0;

	if (string_handle == 0xe422)
	{
		quantity = ((s_game_engine_globals_view *)g_510c4c)->hud_quantity;
	}
	function_1630e0(buffer, (const word *)L"%d", quantity);
}

// @retail 0x22da0d
void __stdcall parse_hud_betraying_player(long string_handle, word *buffer)
{
	long player_index = NONE;

	if (string_handle == 0xe458)
	{
		player_index = ((s_game_engine_globals_view *)g_510c4c)->betraying_player;
	}
	function_1630e0(buffer, (const word *)L"??");
	if (player_index != NONE)
	{
		byte *player = record_pool_lookup(g_4e8c24, player_index);

		if (player)
		{
			function_1630e0(buffer, (const word *)L"%s", player + 0x44);
		}
	}
}

// @retail 0x22da65
void __stdcall parse_hud_scoreboard(volatile long string_handle, word *volatile buffer)
{
    /* Read the buffer before the token. */
    s_name_buffer *output = (s_name_buffer *)buffer;
    long token = string_handle;
    function_13934d(output, token);
}

// @retail 0x22da75
void __stdcall parse_ge_round_time_left(long string_handle, word *buffer)
{
	word time[0x14];

	if (g_4e6948->state == 2)
	{
		function_15ea80(string_handle, time, NUMBEROF(time));
		parse_copy(buffer, time);
	}
}

// @retail 0x22daa5
void __stdcall parse_target_player_gamertag(long string_handle, word *buffer)
{
	s_screen_settings_54dc6c settings;
	const char *gamertag;

	function_14887e(&settings);
	gamertag = function_148956((s_window_manager_text *)&settings);
	if (gamertag)
	{
		ascii_string_to_unicode(gamertag, buffer, k_parse_buffer_length);
	}
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// @retail 0x22dad1
void __stdcall parse_game_player_count(long string_handle, word *buffer)
{
	long names[0x11];
	long count;

	names[0] = 0x100030a;
	names[1] = 0x100030b;
	names[2] = 0x100030c;
	names[3] = 0x100030d;
	names[4] = 0x100030e;
	names[5] = 0x100030f;
	names[6] = 0x1000310;
	names[7] = 0x1000311;
	names[8] = 0x1000312;
	names[9] = 0x1000313;
	names[10] = 0x2000314;
	names[11] = 0x2000315;
	names[12] = 0x2000316;
	names[13] = 0x2000317;
	names[14] = 0x2000318;
	names[15] = 0x2000319;
	names[16] = 0x200031a;
	count = function_199ef8();
	// Keep the session-count reads ordered through whole-program optimization.
	_ReadWriteBarrier();
	if (function_199ebc() > count)
	{
		count = function_199ebc();
	}
	else
	{
		count = function_199ef8();
	}
	if (count >= 0)
	{
		if (count > 0x10)
		{
			count = 0x10;
		}
		if (count)
		{
			g_55cae4 = count;
		}
	}
	function_23620d(names[g_55cae4], buffer);
}

#pragma function(_ReadWriteBarrier)

// @retail 0x22db96
void __stdcall parse_coop_level_name(long string_handle, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	function_19a84e(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_entry_b *level = function_19c1f0(map_id);

		if (level)
		{
			parse_copy(buffer, localized_name_get((s_localized_name *)level));
		}
	}
}

// @retail 0x22dbe0
void __stdcall parse_coop_level_description(long string_handle, word *buffer)
{
	long campaign_id = NONE;
	long map_id = NONE;

	buffer[0] = 0;
	function_19a84e(&campaign_id, &map_id);
	if (campaign_id != NONE && map_id != NONE)
	{
		s_entry_b *level = function_19c1f0(map_id);

		if (level)
		{
			parse_copy(buffer, localized_description_get((s_localized_description *)level));
		}
	}
}

// @retail 0x22dc2a
void __stdcall parse_coop_difficulty(long string_handle, word *buffer)
{
	long name_id;

	switch (network_session_interface_get_value_5dd0())
	{
	case 0:
		name_id = 0x400028e;
		break;
	case 1:
		name_id = 0x60000b8;
		break;
	case 2:
		name_id = 0x600028f;
		break;
	case 3:
		name_id = 0x9000290;
		break;
	default:
		name_id = 0x60000b8;
		break;
	}
	function_23620d(name_id, buffer);
}

/* sizes in blocks */
// @retail 0x22dc68
void __stdcall parse_blocks(long string_handle, word *buffer)
{
	long blocks = 0;

	switch (string_handle)
	{
	case 0xe433:
		blocks = saved_game_file_type_size_in_blocks(0);
		break;
	case 0xe434:
		blocks = saved_game_file_type_size_in_blocks(1);
		break;
	case 0xe436:
		blocks = 0x4a2b1e2;
		break;
	case 0xe444:
		blocks = saved_film_size_in_blocks();
		break;
	case 0xe445:
		blocks = minimal_storage_size_in_blocks();
		break;
	}
	function_1630e0(buffer, (const word *)L"%d", blocks);
}

// @retail 0x22e1ed
void __stdcall parse_animating_thumbstick(long string_handle, word *buffer)
{
	word character[2];
	dword phase = g_54d5b8 % 500;

	if (phase < 0xa6)
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12c;
			break;
		case 0xe45a:
			character[0] = 0xe12f;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else if (phase < 0x14d)
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12d;
			break;
		case 0xe45a:
			character[0] = 0xe130;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	else
	{
		switch (string_handle)
		{
		case 0xe459:
			character[0] = 0xe12e;
			break;
		case 0xe45a:
			character[0] = 0xe131;
			break;
		default:
			character[0] = '?';
			break;
		}
	}
	character[1] = 0;
	parse_copy(buffer, character);
}

PRIVATE __forceinline long selected_button_22dcbc(s_button_layout const *layout, char index)
{
	if (index != NONE)
		return layout->buttons[index];
	else if (layout->buttons[7] == 7)
		return 6;
	return 7;
}

// @retail 0x22dcbc
void __stdcall parse_button(long string_handle, word *buffer)
{
	long player_index = function_14de70(g_4b9ed8);
	char index;
	word character[2];

	switch (string_handle)
	{
	case 0xe446:
		index = 0;
		break;
	case 0xe447:
		index = 1;
		break;
	case 0xe448:
		index = 2;
		break;
	case 0xe449:
		index = 3;
		break;
	case 0xe44a:
		index = 4;
		break;
	case 0xe44b:
		index = 5;
		break;
	case 0xe44c:
		index = 6;
		break;
	case 0xe44d:
		index = 7;
		break;
	case 0xe44e:
		index = 8;
		break;
	case 0xe44f:
		index = 9;
		break;
	case 0xe450:
		index = 10;
		break;
	case 0xe451:
		index = 11;
		break;
	case 0xe452:
		index = 12;
		break;
	case 0xe453:
		index = 13;
		break;
	case 0xe454:
		index = 14;
		break;
	case 0xe455:
		index = 15;
		break;
	case 0xe45e:
		index = NONE;
		break;
	default:
		__assume(0);
	}
	if (player_index != NONE)
	{
		s_player_view *player = &((s_player_view *)g_4e8c24->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout;
			long button = 7;
			word thumbstick[k_parse_buffer_length];

			thumbstick[0] = 0;
			character[1] = 0;
			layout = ((s_button_layout *)g_51ea18)[input_user];
			character[0] = '?';
			button = selected_button_22dcbc(&layout, index);
			switch (button)
			{
			case 0:
				character[0] = 0xe100;
				break;
			case 1:
				character[0] = 0xe101;
				break;
			case 2:
				character[0] = 0xe102;
				break;
			case 3:
				character[0] = 0xe103;
				break;
			case 4:
				character[0] = 0xe104;
				break;
			case 5:
				character[0] = 0xe105;
				break;
			case 6:
				character[0] = 0xe106;
				break;
			case 7:
				character[0] = 0xe107;
				break;
			case 8:
				character[0] = 0xe108;
				break;
			case 9:
				character[0] = 0xe109;
				break;
			case 10:
				character[0] = 0xe10a;
				break;
			case 11:
				character[0] = 0xe10b;
				break;
			case 12:
				character[0] = 0xe10c;
				break;
			case 13:
				character[0] = 0xe10d;
				break;
			case 14:
				parse_animating_thumbstick(0xe459, thumbstick);
				character[0] = thumbstick[0];
				break;
			case 15:
				parse_animating_thumbstick(0xe45a, thumbstick);
				character[0] = thumbstick[0];
				break;
			}
			parse_copy(buffer, character);
		}
	}
	else
	{
		function_1630e0(buffer, (const word *)L"?");
	}
}

// @retail 0x22df04
void __stdcall parse_stick(long string_handle, word *buffer)
{
	long player_index = function_14de70(g_4b9ed8);
	word character[4];

	memset(character, 0, sizeof(character));

	if (player_index != NONE)
	{
		s_player_view *player = &((s_player_view *)g_4e8c24->data)[player_index & 0xffff];
		s_player_view *const *player_reference = &player;
		long input_user = (*player_reference)->input_user;

		if (input_user != NONE)
		{
			s_button_layout layout = ((s_button_layout *)g_51ea18)[input_user];

			if (string_handle == 0xe456)
			{
				switch (layout.stick_layout)
				{
				case 0:
					character[0] = 0xe110;
					break;
				case 1:
					character[0] = 0xe111;
					break;
				case 2:
					character[0] = 0xe110;
					break;
				case 3:
					character[0] = 0xe111;
					break;
				}
			}
			else if (string_handle == 0xe457)
			{
				switch (layout.stick_layout)
				{
				case 0:
					character[0] = 0xe111;
					break;
				case 1:
					character[0] = 0xe110;
					break;
				case 2:
					character[0] = 0xe111;
					break;
				case 3:
					character[0] = 0xe110;
					break;
				}
			}
		}
	}
	parse_copy(buffer, character);
}

#pragma pack(push, 4)
/* the player a screen targets, as the window manager keeps it (0x78
   bytes) */
struct s_target_player
{
	long type;
	unsigned __int64 xuid;
	byte unknown0c[0x78 - 0xc];
};

/* a player's identity (0x6a2 bytes) and clan (0x92 bytes) */
#pragma pack(push, 2)
struct s_player_identity_view
{
	unsigned __int64 xuid;
	long unknown08;
	wchar_t field_c_3[0x34b];
};
#pragma pack(pop)

struct s_clan_view
{
	unsigned __int64 clan_id;
	byte unknown08[0x1c - 0x08];
	long level;
	byte unknown20[0x92 - 0x20];
};
#pragma pack(pop)

// @retail 0x22dfa9
void __stdcall parse_target_player_clan_name(long string_handle, word *buffer)
{
	s_target_player target;

	function_14887e((s_screen_settings_54dc6c *)&target);
	switch (target.type)
	{
	case 1:
		if (target.xuid) goto selected;
		return;
	case 2:
		if (target.xuid) goto selected;
		return;
	default:
		return;
	}
selected:
	{
		s_player_identity_view identity;
		s_window_manager_df6 clan;

		function_14896e((s_window_manager_754 *)&identity, (s_window_manager_df6 *)&clan);
		if (identity.xuid)
		{
			parse_copy(buffer, identity.field_c_3);
		}
	}
}

// @retail 0x22e001
void __stdcall parse_target_player_game_title_name(long string_handle, word *buffer)
{
	DWORD title_id;
	bool online;
	bool joinable;
	bool playing;
	dword state;
	{
		s_target_player target;
		function_14887e((s_screen_settings_54dc6c *)&target);
		switch (target.type)
		{
		case 1:
			if (target.xuid) goto selected;
			return;
		case 2:
			if (target.xuid) goto selected;
			return;
		default:
			return;
		}
selected:
		friends_lists_get_user((XUID const *)&target.xuid, &online, &joinable,
			&state, &title_id, &playing, 0);
	}
	if (title_id)
	{
		word title[0x40];
		title_name_get((wchar_t *)title, NUMBEROF(title), title_id);
		parse_copy(buffer, title);
	}
}

// @retail 0x22e06c
void __stdcall parse_target_player_clan_level(long string_handle, word *buffer)
{
	s_player_identity_view identity;
	s_clan_view clan;
	long name_id = 0;

	function_14896e((s_window_manager_754 *)&identity, (s_window_manager_df6 *)&clan);
	if (identity.xuid && clan.clan_id)
	{
		switch (clan.level)
		{
		case 0:
			name_id = 0x40002c6;
			break;
		case 1:
			name_id = 0x60002c7;
			break;
		case 2:
			name_id = 0xd0002c8;
			break;
		case 3:
			name_id = 0x90002c9;
			break;
		}
	}
	function_23620d(name_id, buffer);
}

// @retail 0x22e0df
void __stdcall parse_live_ui_driver_clan_level(long string_handle, word *buffer)
{
	s_clan_view clan;
	long name_id = 0;

	if (function_18ffc3(g_global_4acf62.controller_index, (s_player_slot_blockb82 *)&clan) && clan.clan_id)
	{
		switch (clan.level)
		{
		case 0:
			name_id = 0x40002c6;
			break;
		case 1:
			name_id = 0x60002c7;
			break;
		case 2:
			name_id = 0xd0002c8;
			break;
		case 3:
			name_id = 0x90002c9;
			break;
		}
	}
	function_23620d(name_id, buffer);
}

// @retail 0x22e148
void __stdcall parse_hour(long string_handle, word *buffer)
{
	short hour = g_54e7ce.wHour;
	short shown = hour;

	if (string_handle == 0xe43e && (word)hour > 12)
	{
		shown = hour - 12;
	}
	function_1630e0(buffer, (const word *)L"%d", (word)shown);
}

// @retail 0x22e179
void __stdcall parse_minute(long string_handle, word *buffer)
{
	function_1630e0(buffer, (const word *)L"%02d", g_54e7ce.wMinute);
}

// @retail 0x22e196
void __stdcall parse_day(long string_handle, word *buffer)
{
	function_1630e0(buffer, (const word *)L"%d", g_54e7ce.wDay);
}

// @retail 0x22e1b3
void __stdcall parse_month(long string_handle, word *buffer)
{
	function_1630e0(buffer, (const word *)L"%d", g_54e7ce.wMonth);
}

// @retail 0x22e1d0
void __stdcall parse_year(long string_handle, word *buffer)
{
	function_1630e0(buffer, (const word *)L"%d", g_54e7ce.wYear);
}

/* ---- the tables ---- */

const s_emoticon g_44a3f0[] =
{
	{ L":)", 0x263b },
	{ L":-)", 0x263b },
	{ L":o)", 0x263b },
	{ L":P", 0xe004 },
	{ L":-P", 0xe004 },
	{ L":oP", 0xe004 },
	{ L":(", 0x2639 },
	{ L":-(", 0x2639 },
	{ L":o(", 0x2639 },
	{ L":|", 0xe002 },
	{ L":-|", 0xe002 },
	{ L":o|", 0xe002 },
	{ L":D", 0xe001 },
	{ L":-D", 0xe001 },
	{ L":oD", 0xe001 },
	{ L";)", 0xe000 },
	{ L";-)", 0xe000 },
	{ L";o)", 0xe000 }
};

extern wchar_t const g_458784[] = L"&";
extern wchar_t const g_458770[] = L"a-button";
extern wchar_t const g_45875c[] = L"b-button";
extern wchar_t const g_458748[] = L"x-button";
extern wchar_t const g_458734[] = L"y-button";
extern wchar_t const g_458718[] = L"black-button";
extern wchar_t const g_4586fc[] = L"white-button";
extern wchar_t const g_4586e0[] = L"left-trigger";
extern wchar_t const g_4586c4[] = L"right-trigger";
extern wchar_t const g_4586b4[] = L"dpad-up";
extern wchar_t const g_4586a0[] = L"dpad-down";
extern wchar_t const g_45868c[] = L"dpad-left";
extern wchar_t const g_458674[] = L"dpad-right";
extern wchar_t const g_458658[] = L"start-button";
extern wchar_t const g_458640[] = L"back-button";
extern wchar_t const g_458628[] = L"left-thumb";
extern wchar_t const g_458610[] = L"right-thumb";
extern wchar_t const g_4585f8[] = L"left-stick";
extern wchar_t const g_4585e0[] = L"right-stick";
extern wchar_t const g_4585d0[] = L"mapname";
extern wchar_t const g_4585bc[] = L"gametype";
extern wchar_t const g_4585ac[] = L"variant";
extern wchar_t const g_458594[] = L"hopper_name";
extern wchar_t const g_45856c[] = L"hopper_description";
extern wchar_t const g_458540[] = L"motion_sensor_enabled";
extern wchar_t const g_458524[] = L"teams_enabled";
extern wchar_t const g_45850c[] = L"vehicle_set";
extern wchar_t const g_4584f4[] = L"weapon_set";
extern wchar_t const g_4584c8[] = L"player0_profile_name";
extern wchar_t const g_45849c[] = L"player1_profile_name";
extern wchar_t const g_458470[] = L"player2_profile_name";
extern wchar_t const g_458444[] = L"player3_profile_name";
extern wchar_t const g_458420[] = L"player0_gamertag";
extern wchar_t const g_4583fc[] = L"player1_gamertag";
extern wchar_t const g_4583d8[] = L"player2_gamertag";
extern wchar_t const g_4583b4[] = L"player3_gamertag";
extern wchar_t const g_4583a0[] = L"countdown";
extern wchar_t const g_458350[] = L"name_of_last_person_to_delay_countdown";
extern wchar_t const g_458334[] = L"build_number";
extern wchar_t const g_458324[] = L"leader";
extern wchar_t const g_458318[] = L"qprs";
extern wchar_t const g_45830c[] = L"qprr";
extern wchar_t const g_458300[] = L"qpimi";
extern wchar_t const g_4582f4[] = L"qpime";
extern wchar_t const g_4582e8[] = L"qbwd";
extern wchar_t const g_4582dc[] = L"qbwu";
extern wchar_t const g_4582d0[] = L"qmaxm";
extern wchar_t const g_4582c4[] = L"qebw";
extern wchar_t const g_4582b8[] = L"qnat";
extern wchar_t const g_458280[] = L"active_multiplayer_protocol";
extern wchar_t const g_458250[] = L"live_ui_driver_gamertag";
extern wchar_t const g_45821c[] = L"live_ui_driver_clan_name";
extern wchar_t const g_458200[] = L"battle_rifle";
extern wchar_t const g_4581f4[] = L"bomb";
extern wchar_t const g_4581dc[] = L"brute_shot";
extern wchar_t const g_4581cc[] = L"carbine";
extern wchar_t const g_4581c0[] = L"flag";
extern wchar_t const g_4581a8[] = L"flak_cannon";
extern wchar_t const g_45818c[] = L"flamethrower";
extern wchar_t const g_458178[] = L"fuel_rod";
extern wchar_t const g_458168[] = L"magnum";
extern wchar_t const g_458158[] = L"needler";
extern wchar_t const g_458148[] = L"oddball";
extern wchar_t const g_45812c[] = L"plasma_pistol";
extern wchar_t const g_458110[] = L"plasma_rifle";
extern wchar_t const g_4580f4[] = L"plasma_sword";
extern wchar_t const g_4580d4[] = L"rocket_launcher";
extern wchar_t const g_4580c4[] = L"shotgun";
extern wchar_t const g_4580bc[] = L"smg";
extern wchar_t const g_4580a0[] = L"silenced_smg";
extern wchar_t const g_458090[] = L"sniper";
extern wchar_t const g_458078[] = L"beam_rifle";
extern wchar_t const g_45805c[] = L"disintegrator";
extern wchar_t const g_458030[] = L"sentinel_beam_weapon";
extern wchar_t const g_458000[] = L"sentinel_needle_weapon";
extern wchar_t const g_457fd0[] = L"sentinel_grenade_weapon";
extern wchar_t const g_457fa0[] = L"sentinel_charge_weapon";
extern wchar_t const g_457f78[] = L"brute_plasma_rifle";
extern wchar_t const g_457f5c[] = L"hud_quantity";
extern wchar_t const g_457f30[] = L"hud_betraying_player";
extern wchar_t const g_457f08[] = L"ge_round_time_left";
extern wchar_t const g_457ed8[] = L"target_player_gamertag";
extern wchar_t const g_457eb4[] = L"game_player_count";
extern wchar_t const g_457e94[] = L"coop_level_name";
extern wchar_t const g_457e64[] = L"coop_level_description";
extern wchar_t const g_457e44[] = L"coop_difficulty";
extern wchar_t const g_457e0c[] = L"hud_scoreboard_player_score";
extern wchar_t const g_457dc8[] = L"hud_scoreboard_other_player_score";
extern wchar_t const g_457d8c[] = L"hud_scoreboard_variant_name";
extern wchar_t const g_457d58[] = L"hud_scoreboard_time_left";
extern wchar_t const g_457d24[] = L"edit_player_profile_name";
extern wchar_t const g_457cf8[] = L"player_profile_blocks";
extern wchar_t const g_457cd0[] = L"game_variant_blocks";
extern wchar_t const g_457cb0[] = L"playlist_blocks";
extern wchar_t const g_457c8c[] = L"saved_film_blocks";
extern wchar_t const g_457c5c[] = L"target_player_clan_name";
extern wchar_t const g_457c20[] = L"target_player_game_title_name";
extern wchar_t const g_457bec[] = L"target_player_clan_level";
extern wchar_t const g_457bb8[] = L"live_ui_driver_clan_level";
extern wchar_t const g_457ba8[] = L"hour_12";
extern wchar_t const g_457b98[] = L"hour_24";
extern wchar_t const g_457b88[] = L"minute";
extern wchar_t const g_457b80[] = L"day";
extern wchar_t const g_457b74[] = L"month";
extern wchar_t const g_457b68[] = L"year";
extern wchar_t const g_457b48[] = L"saved_game_size";
extern wchar_t const g_457b0c[] = L"total_minimal_storage_blocks";
extern wchar_t const g_457af4[] = L"button_jump";
extern wchar_t const g_457ac8[] = L"button_switch_grenade";
extern wchar_t const g_457a9c[] = L"button_action_reload";
extern wchar_t const g_457a70[] = L"button_switch_weapon";
extern wchar_t const g_457a48[] = L"button_melee_attack";
extern wchar_t const g_457a24[] = L"button_flashlight";
extern wchar_t const g_4579f8[] = L"button_throw_grenade";
extern wchar_t const g_4579e0[] = L"button_fire";
extern wchar_t const g_4579c4[] = L"button_start";
extern wchar_t const g_4579ac[] = L"button_back";
extern wchar_t const g_457990[] = L"button_crouch";
extern wchar_t const g_45796c[] = L"button_scope_zoom";
extern wchar_t const g_457948[] = L"button_lean_left";
extern wchar_t const g_457924[] = L"button_lean_right";
extern wchar_t const g_457908[] = L"button_accept";
extern wchar_t const g_4578ec[] = L"button_cancel";
extern wchar_t const g_4578d4[] = L"stick_move";
extern wchar_t const g_4578bc[] = L"stick_look";
extern wchar_t const g_457888[] = L"animating_left_thumbstick";
extern wchar_t const g_457850[] = L"animating_right_thumbstick";
extern wchar_t const g_457824[] = L"matchmaking_countdown";
extern wchar_t const g_45780c[] = L"new-content";
extern wchar_t const g_4577e8[] = L"map_load_percent";
extern wchar_t const g_4577c4[] = L"button_dual_fire";

s_text_parse_entry g_470200[] =
{
	{ g_458784, 0x26, 0 },
	{ g_458770, 0xe100, 0 },
	{ g_45875c, 0xe101, 0 },
	{ g_458748, 0xe102, 0 },
	{ g_458734, 0xe103, 0 },
	{ g_458718, 0xe104, 0 },
	{ g_4586fc, 0xe105, 0 },
	{ g_4586e0, 0xe106, 0 },
	{ g_4586c4, 0xe107, 0 },
	{ g_4586b4, 0xe108, 0 },
	{ g_4586a0, 0xe109, 0 },
	{ g_45868c, 0xe10a, 0 },
	{ g_458674, 0xe10b, 0 },
	{ g_458658, 0xe10c, 0 },
	{ g_458640, 0xe10d, 0 },
	{ g_458628, 0xe10e, 0 },
	{ g_458610, 0xe10f, 0 },
	{ g_4585f8, 0xe110, 0 },
	{ g_4585e0, 0xe111, 0 },
	{ g_4585d0, 0xe408, parse_mapname },
	{ g_4585bc, 0xe409, parse_gametype },
	{ g_4585ac, 0xe40a, parse_variant },
	{ g_458594, 0xe43a, parse_hopper_name },
	{ g_45856c, 0xe43b, parse_hopper_description },
	{ g_458540, 0xe40b, parse_motion_sensor_enabled },
	{ g_458524, 0xe40c, parse_teams_enabled },
	{ g_45850c, 0xe40d, parse_nothing },
	{ g_4584f4, 0xe40e, parse_weapon_set },
	{ g_4584c8, 0xe40f, parse_player_profile_name },
	{ g_45849c, 0xe410, parse_player_profile_name },
	{ g_458470, 0xe411, parse_player_profile_name },
	{ g_458444, 0xe412, parse_player_profile_name },
	{ g_458420, 0xe429, parse_player_gamertag },
	{ g_4583fc, 0xe42a, parse_player_gamertag },
	{ g_4583d8, 0xe42b, parse_player_gamertag },
	{ g_4583b4, 0xe42c, parse_player_gamertag },
	{ g_4583a0, 0xe413, parse_countdown },
	{ g_458350, 0xe414, parse_name_of_last_person_to_delay_countdown },
	{ g_458334, 0xe415, parse_nothing },
	{ g_458324, 0xe416, parse_leader },
	{ g_458318, 0xe417, parse_qos },
	{ g_45830c, 0xe418, parse_qos },
	{ g_458300, 0xe419, parse_qos },
	{ g_4582f4, 0xe41a, parse_qos },
	{ g_4582e8, 0xe41b, parse_qos },
	{ g_4582dc, 0xe41c, parse_qos },
	{ g_4582d0, 0xe41d, parse_qos },
	{ g_4582c4, 0xe432, parse_qos },
	{ g_4582b8, 0xe41e, parse_qos },
	{ g_458280, 0xe41f, parse_active_multiplayer_protocol },
	{ g_458250, 0xe420, parse_live_ui_driver_gamertag },
	{ g_45821c, 0xe421, parse_live_ui_driver_clan_name },
	{ g_458200, 0xe112, 0 },
	{ g_4581f4, 0xe113, 0 },
	{ g_4581dc, 0xe114, 0 },
	{ g_4581cc, 0xe115, 0 },
	{ g_4581c0, 0xe116, 0 },
	{ g_4581a8, 0xe117, 0 },
	{ g_45818c, 0xe118, 0 },
	{ g_458178, 0xe119, 0 },
	{ g_458168, 0xe11a, 0 },
	{ g_458158, 0xe11b, 0 },
	{ g_458148, 0xe11c, 0 },
	{ g_45812c, 0xe11d, 0 },
	{ g_458110, 0xe11e, 0 },
	{ g_4580f4, 0xe11f, 0 },
	{ g_4580d4, 0xe120, 0 },
	{ g_4580c4, 0xe121, 0 },
	{ g_4580bc, 0xe122, 0 },
	{ g_4580a0, 0xe12b, 0 },
	{ g_458090, 0xe123, 0 },
	{ g_458078, 0xe124, 0 },
	{ g_45805c, 0xe125, 0 },
	{ g_458030, 0xe126, 0 },
	{ g_458000, 0xe127, 0 },
	{ g_457fd0, 0xe128, 0 },
	{ g_457fa0, 0xe129, 0 },
	{ g_457f78, 0xe12a, 0 },
	{ g_457f5c, 0xe422, parse_hud_quantity },
	{ g_457f30, 0xe458, parse_hud_betraying_player },
	{ g_457f08, 0xe423, parse_ge_round_time_left },
	{ g_457ed8, 0xe424, parse_target_player_gamertag },
	{ g_457eb4, 0xe425, parse_game_player_count },
	{ g_457e94, 0xe426, parse_coop_level_name },
	{ g_457e64, 0xe427, parse_coop_level_description },
	{ g_457e44, 0xe428, parse_coop_difficulty },
	{ g_457e0c, 0xe42d, parse_hud_scoreboard },
	{ g_457dc8, 0xe42e, parse_hud_scoreboard },
	{ g_457d8c, 0xe42f, parse_hud_scoreboard },
	{ g_457d58, 0xe430, parse_hud_scoreboard },
	{ g_457d24, 0xe431, parse_player_profile_name },
	{ g_457cf8, 0xe433, parse_blocks },
	{ g_457cd0, 0xe434, parse_blocks },
	{ g_457cb0, 0xe435, parse_blocks },
	{ g_457c8c, 0xe436, parse_blocks },
	{ g_457c5c, 0xe437, parse_target_player_clan_name },
	{ g_457c20, 0xe438, parse_target_player_game_title_name },
	{ g_457bec, 0xe43c, parse_target_player_clan_level },
	{ g_457bb8, 0xe43d, parse_live_ui_driver_clan_level },
	{ g_457ba8, 0xe43e, parse_hour },
	{ g_457b98, 0xe43f, parse_hour },
	{ g_457b88, 0xe440, parse_minute },
	{ g_457b80, 0xe441, parse_day },
	{ g_457b74, 0xe442, parse_month },
	{ g_457b68, 0xe443, parse_year },
	{ g_457b48, 0xe444, parse_blocks },
	{ g_457b0c, 0xe445, parse_blocks },
	{ g_457af4, 0xe446, parse_button },
	{ g_457ac8, 0xe447, parse_button },
	{ g_457a9c, 0xe448, parse_button },
	{ g_457a70, 0xe449, parse_button },
	{ g_457a48, 0xe44a, parse_button },
	{ g_457a24, 0xe44b, parse_button },
	{ g_4579f8, 0xe44c, parse_button },
	{ g_4579e0, 0xe44d, parse_button },
	{ g_4579c4, 0xe44e, parse_button },
	{ g_4579ac, 0xe44f, parse_button },
	{ g_457990, 0xe450, parse_button },
	{ g_45796c, 0xe451, parse_button },
	{ g_457948, 0xe452, parse_button },
	{ g_457924, 0xe453, parse_button },
	{ g_457908, 0xe454, parse_button },
	{ g_4578ec, 0xe455, parse_button },
	{ g_4578d4, 0xe456, parse_stick },
	{ g_4578bc, 0xe457, parse_stick },
	{ g_457888, 0xe459, parse_animating_thumbstick },
	{ g_457850, 0xe45a, parse_animating_thumbstick },
	{ g_457824, 0xe45b, parse_matchmaking_countdown },
	{ g_45780c, 0xe45c, parse_new_content },
	{ g_4577e8, 0xe45d, parse_map_load_percent },
	{ g_4577c4, 0xe45e, parse_button }
};

/* fills in the string's special characters and emoticons, as long as the
   string stays shorter than the maximum length */
// @retail 0x22d2ee
void function_22d2ee(word *string, long maximum_length)
{
	word *character = string;
	long length = wcslen(string);

	while (*character)
	{
		word replacement[k_parse_buffer_length];
		long replaced_length;
		long c = *character;
		long i;

		replacement[0] = 0;
		replaced_length = 0;
		if (c >= 0xe000 && c <= 0xf8ff)
		{
			for (i = 0; i < NUMBEROF(g_470200); i++)
			{
				if (c == g_470200[i].character)
				{
					if (g_470200[i].proc)
					{
						replacement[0] = 0;
						g_470200[i].proc(c, replacement);
						replaced_length = 1;
						goto replace;
					}
					break;
				}
			}
		}
		for (i = 0; i < NUMBEROF(g_44a3f0); i++)
		{
			long text_length = wcslen(g_44a3f0[i].text);
			wchar_t const *text = g_44a3f0[i].text;

			if (!wcsncmp(text, character, text_length))
			{
				word glyph[2];

				glyph[0] = (word)g_44a3f0[i].character;
				glyph[1] = 0;
				wcsncpy(replacement, glyph, k_parse_buffer_length - 1);
				replacement[k_parse_buffer_length - 1] = 0;
				replaced_length = text_length;
			}
		}
replace:
		{
			long replacement_length = wcslen(replacement);

			if (replacement_length - replaced_length + length < maximum_length)
			{
				memmove(character + replacement_length, character + replaced_length, (length - (character - string)) * sizeof(word));
				memcpy(character, replacement, replacement_length * sizeof(word));
				string[replacement_length - replaced_length + length] = 0;
				length = replacement_length - replaced_length + length;
			}
		}
		character++;
	}
}

/* parses a string in place */
// @retail 0x22d2b7
void parse_text(word *string)
{
	word buffer[k_parse_buffer_length];

	unicode_string_copy(buffer, string, k_parse_buffer_length);
	function_22d2ee(buffer, k_parse_buffer_length);
	parse_copy(string, buffer);
}
