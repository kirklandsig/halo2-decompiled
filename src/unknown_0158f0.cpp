#include "surface_resource_pairs.h"
// @flags /O2 /Gr
#include "palette_cache_storage.h"
#include "palette_storage.h"
/* UNKNOWN_0158F0.CPP: D3D texture and palette creation (the D3D header
   allocation is inlined from the SDK's D3DDevice_CreateTexture2) */

#include "unknown_11c920.h"
#include <xtl.h>
#include "globals.h"

namespace D3D
{
	struct CDevice
	{
		void LazySetStateVB(dword value);
		static dword m_PushSegmentSize;
	};

	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

// Retail has two 24-entry format rows; unrelated data starts at 0x450828.
// Values map bitmap formats to hardware formats, with -1 for unsupported ones.
long g_450768[2][24] = {
    {0x19, 0, 1, 0x1a, -1, -1, 5, -1, 2, 4, 7, 6,
     -1, -1, 0xc, 0xe, 0xf, 0xb, 0xb, -1, -1, -1, 0x28, 0x28},
    {0x1f, 0x13, 0x1b, 0x20, -1, -1, 0x11, -1, 0x10, 0x1d, 0x1e, 0x12,
     -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 0x17, 0x17}
};
dword g_43e8a8[12] = { 0, 1, 2, 1, 1, 1, 8, 0x208, 8, 1, 0, 1 };
long g_43e8d8[6] = { 3, 2, 1, 0, 32, 64 };

s_surface_resource_pairs g_surface_resource_pairs;
D3DResource *g_485ae4;
D3DResource *g_485ae8;
D3DResource *g_485aec;

// @retail 0x14a60
void function_014a60(void)
{
	if (g_509378)
	{
		D3DResource_Release(g_509378);
		g_509378 = NULL;
	}
	if (g_509380)
	{
		D3DResource_Release(g_509380);
		g_509380 = NULL;
	}
	if (g_509374)
	{
		D3DResource_Release(g_509374);
		g_509374 = NULL;
	}
	if (g_50937c)
	{
		D3DResource_Release(g_50937c);
		g_50937c = NULL;
	}
}

// @retail 0x1d2a0
void function_01d2a0(void)
{
	if (g_485ae4)
	{
		D3DResource_Release(g_485ae4);
		g_485ae4 = NULL;
	}
	if (g_485ae8)
	{
		D3DResource_Release(g_485ae8);
		g_485ae8 = NULL;
	}
	if (g_485aec)
	{
		D3DResource_Release(g_485aec);
		g_485aec = NULL;
	}
}

/* the palette tag data: a list of palette groups, each pointing at 256-color
   palettes (0x400 bytes apart) that are loaded into D3D palette headers */
struct s_palette_group
{
	byte unknown00[8];
	long palette_count;
	dword palettes;
	byte unknown10[0x58];
};

struct s_palette_tag_data
{
	byte unknown00[0x80];
	long group_count;
	s_palette_group *groups;
};

/* one entry of the global array at +0x214; the palette tag index is at +0x1c */
struct s_palette_source
{
	byte unknown00[0x1c];
	long tag_index;
	byte unknown20[0x24];
};


long g_484dc0[4];
long g_467000 = NONE;
long g_5093ac;
dword **g_407488;


// score MATCH (was 21; fast build 24):
// b13B (11-17) walk against retail, fast build on r846: no logic difference. Format is a word (movsx at 0x158f4),
// the flag byte as movzx (0x158f1), the table loads (0x158fe, 0x15909), the pushes into 0x3fde00 (0x1591e-0x1592f),
// the 0x10000 test (0x15936), the header fill (0x1597c-0x159a2) and ret 0x10 match. Caller 0x1d000 sign-extends before
// each push (0x1d0a5-0x1d0b5) and `out` travels in ebx (0x1d0b9), so the declared types stand: no type change.
// Left: the failure tail. Retail makes the NULL in a register (xor ecx,ecx at 0x15971, mov [ebx],ecx at 0x15976) where
// ours stores an immediate (the 2 bytes of size). Same tail in retail 0x15b10 (0x15b4c-0x15b51). Tried, fast scores:
// the store as `*out = texture`, a result flag or pointer, a flag branch, a store helper (24); store before the test,
// `return *out != NULL`, the SDK's HRESULT CreateTexture (35-53, `out` then leaves ebx: ret 0x14); no store on failure
// (23, drops retail's store at 0x15976: behaviour change, rejected).
// b16K (11-17) fast build on r852: the tail as 0x15a60's (b16A below), the result pointer and the flag assigned in
// both arms of one if/else, then one store and one return: 184 bytes, retail's xor ecx,ecx (0x15971) and mov [ebx],ecx
// (0x15976); only the 3 library-call targets differ in the fast image (they differ in its 24 as well). The parameter
// order stands: 0x1d0e0 sets ebx, al, ecx (0x1d0ec-0x1d0f3), last to first in declared order. Caller 0x14850 MATCH.
// @retail 0x158f0
bool function_0158f0(
	short b,
	byte a,
	long width,
	long height,
	long levels,
	long usage_index,
	D3DTexture **out)
{
	D3DTexture *texture = D3DDevice_CreateTexture2(width, height, 1, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[a][b], D3DRTYPE_TEXTURE);
	D3DTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

// score MATCH (was 21; fast build 24):
// b13B (11-17) walk against retail, fast build on r846: no logic difference. The edge arrives in eax (0x159e0), the
// format in cx (movsx at 0x159c9), usage index and levels are dword stack reads (0x159b0, 0x159d8), the cube type
// and pushes into 0x3fde00 (0x159bd-0x159de), the header fill (0x15a2d-0x15a49) and ret 8 match. Caller 0x1d000 loads
// eax with the sign-extended width and ecx with the format (0x1d06b, 0x1d071): no type change. Left: the failure tail
// (xor ecx,ecx at 0x15a22, mov [ebx],ecx at 0x15a27, ours an immediate store); forms tried are listed at 0x158f0.
// b16K (11-17) fast build on r852: the tail as 0x15a60's, the result pointer and the flag assigned in both arms of one
// if/else, then one store and one return: 169 bytes, only the 3 library-call targets differ in the fast image. The
// parameter order stands: 0x1d0e0 sets ebx, ecx, eax (0x1d12a-0x1d134), last to first in declared order.
// @retail 0x159b0
bool function_0159b0(
	long edge,
	short b,
	long levels,
	long usage_index,
	D3DCubeTexture **out)
{
	D3DCubeTexture *texture = (D3DCubeTexture *)D3DDevice_CreateTexture2(edge, edge, 1, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[0][b], D3DRTYPE_CUBETEXTURE);
	D3DCubeTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

// score MATCH (was 21; fast build 24):
// b13B (11-17) walk against retail, fast build on r846: no logic difference. The format arrives in ax (movsx at
// 0x15a79), the usage index in ecx (0x15a61), width/height/depth/levels are dword stack reads (0x15a6e-0x15a93), the
// volume type, the header fill (0x15ae2-0x15afe) and ret 0x10 match. Caller 0x1d000 loads ebx/eax/ecx at
// 0x1d093-0x1d097: the declared order and types stand, no change. Left: the failure tail (xor ecx,ecx at 0x15ad7,
// mov [ebx],ecx at 0x15adc, ours an immediate store); forms tried are listed at 0x158f0.
// b16A (11-17) walk against retail, fast build on r852: two real forms, both with retail evidence. (1) Parameter order:
// retail's caller 0x1d0e0 loads ebx, then eax (mov eax,9 at 0x1d112), then ecx (xor ecx,ecx at 0x1d117), and 0x1d000
// does the same (mov ebx,edi 0x1d093, mov eax,ebp 0x1d095, xor ecx,ecx 0x1d097); callers set register arguments last
// to first in declared order, so usage_index (ecx) is declared before the format (eax); the stack words and the
// callee's bytes are unchanged, both callers and the declaration in unknown_01cf50.cpp follow. (2) The tail: retail
// keeps the NULL pointer and the false flag as two values (xor ecx,ecx 0x15ad7, xor al,al 0x15ada, mov [ebx],ecx
// 0x15adc) stored/returned once after an if/else pair, which gives 174 bytes with only the 3 library-call targets
// differing in the fast image (they differ in the 24 as well). Tried: `*out = texture` in the failure branch, success
// branch first (24), flag set inside the test (24), result and flag preset then overridden (31), `return *out != NULL`,
// ternary store (47), bool from the compare then null the pointer (35), flag + store (41); `out` leaves ebx in those.
// 0x158f0, 0x159b0 and 0x15b10 share this tail and were not touched (out of this pair's scope): lead for them.
// @retail 0x15a60
bool function_015a60(
	long usage_index,
	short a,
	long width,
	long height,
	long depth,
	long levels,
	D3DVolumeTexture **out)
{
	D3DVolumeTexture *texture = (D3DVolumeTexture *)D3DDevice_CreateTexture2(width, height, depth, levels + 1, g_43e8a8[usage_index], (D3DFORMAT)g_450768[0][a], D3DRTYPE_VOLUMETEXTURE);
	D3DVolumeTexture *result;
	bool created;
	if (texture == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = texture;
		created = true;
	}
	*out = result;
	return created;
}

__declspec(noinline) bool function_015b10(long index, D3DPalette **out);

// score 99 (was 103): D3DDevice_CreatePalette2 stays a call; retail inlines it (b13A below).
// b13A (11-17) walk against retail, fast build on r846: logic matches statement by statement. Retail inlines the SDK's
// D3DDevice_CreatePalette2: alloc 0xc / 0x64800000 (0x15b20), size read from D3D::g_PaletteSize (0x15b2b, its only
// reference: retail holds no out-of-line CreatePalette2), data alloc 0xb6800000 (0x15b38), free 0x24800000 (0x15b47),
// Common = size << 30 | 0x1030001 stored before Data = ptr & 0xfffffff (0x15b63, 0x15b65), no store to Lock; `out`
// arrives in ebx. Here the library's CreatePalette2 stays a call (103; via the IDirect3DDevice8_CreatePalette wrapper
// 86), and writing its body out in this file as a static __forceinline helper (reading the library's
// D3D::g_PaletteSize) gives 20 here and 0x1d3f0 76 -> 64, but DECOMPILING.md says a function that calls the public D3D
// API must call it, so the body still calls D3DDevice_CreatePalette2; why LTCG keeps this one call out of line is open.
// Left: retail keeps the NULL in ecx (xor ecx, ecx at 0x15b4c, mov [ebx], ecx at 0x15b51), ours does pop edi; mov
// [ebx], 0 - the same difference 0x158f0/0x159b0/0x15a60 show with the real inlined body. With the written-out helper:
// body in the function 25, one result variable 23, *out stored before the test 39, a local for the table read 18.
// b16K (11-17) fast build on r852: the tail as 0x15a60's (result and flag assigned in both arms, one store and one
// return) gives 99 (was 103); the rest is still D3DDevice_CreatePalette2 kept out of line, as above.
// GA14 (18 real + 2 diag, fast with 0x14a60..0x15cd0, 0x1d3f0): confirmed 0x15b10 is the sole caller of
// D3DDevice_CreatePalette2 in our build (the library copy, 84 B, 0 data refs); removing __declspec(noinline)
// (inlines 0x15b10 into 0x1d3f0, still calls CreatePalette2), size local, forceinline wrapper, direct return,
// early return, const/enum g_43e8d8, param swap, direct *out, /Ob2, /arch:SSE, /Ox, and diag #pragma inline_depth(255)
// all stay 99 (30 B); diag constant (D3DPALETTESIZE)0 still keeps CreatePalette2 out of line (104, 25 B). Wrappers
// D3DDevice_CreatePalette (86-87), D3DDevice::CreatePalette (81) and IDirect3DDevice8_CreatePalette (76) only lower
// score via spurious HRESULT (0x8007000e) length padding and worsen 0x1d3f0 (77-102), NOT kept. Body restored at 99.
// GB r16: the D3DDevice_CreatePalette2 call wrapped in do { ... } while (0) MATCHES (95/95 B; 0x1d3f0 76 -> 65), not kept:
// a dead loop whose only job is to change the compiler's inlining (the same class as a dead if (0) steer).
// Round 159 (m3 lane 14, fast, 0x1d3f0 in brackets): the call assigned inside the NULL test 99 (76); `return (*out =
// call) != NULL;` 99 (91); the pointer declared in the if condition with two returns 99 (76); a bool from the compare
// and one store 103 (91); the success arm first 99 (76). The SDK call stays out of line in every straight-line form.
// M3 lane 8 r243 (H2M_FAST with 0x1d3f0, its caller; control 99 at 30 B, 0x1d3f0 76): the result and flag preset with
// one `if (palette != NULL)` arm 90 (38 B; 0x1d3f0 80); the palette pointer started NULL and assigned by the call 99
// (76); a bool from the compare and a ternary store 93 (36 B; 0x1d3f0 91); `*out = palette; return palette != NULL;` 99
// (0x1d3f0 91); `*out` stored in each arm of the NULL test 103 (26 B). The SDK call stays out of line in each. Reading:
// the link-time inliner weighs a call by its block's estimated frequency against one link-wide threshold, so only a
// loop around the call (GB r16's dead loop) lifts it over; retail's call sits in the entry block of a function with one
// caller, so retail's threshold or the library body's cost differed from this build's (a link-wide setting, not this
// source).
// M3 lane 14 r163 (H2M_FAST with 0x1d3f0; control 99): the title's allocation override (0x12280) declared without its
// __forceinline 99; the allocation and free overrides (0x12280, 0x122c0) both plain 99; the free override's 0x82 arm
// without its volatile read (diagnostic) 99; both together 99 (the overrides still match; the library body's inline
// cost does not move with them); a __forceinline redeclaration of the SDK call here (diagnostic) 99 (ignored); the NULL
// arm as an early return 103 (26 B). Lead: the SDK library member holding the palette call is the only one of that
// library this build pulls from the library itself (the held members are linked first, in retail's order); its place
// in the link may be what retail's inliner saw.
// GB26 (12 real + 1 flag diag fast trials with 0x1d3f0 and file peers; control 99 at 30 B, 0x1d3f0 76): `extern const`
// `g_43e8d8` with retail values {3,2,1,0,32,64} 99 (0x1d3f0 76), + no `noinline` 99 (0x1d3f0 75); `result = palette;
// created = true; if (!palette)` 99; `bool created` branch `*out` 93 (36 B, 0x1d3f0 91); `*out = NULL` before call 99
// (+ no `noinline` 99, 0x1d3f0 110); `if (D3DPalette *palette = ...)` 99; ternary `*out` 99 (0x1d3f0 91); no `noinline`
// + direct return 99 (0x1d3f0 69); `dest = out` alias 99; `*(g_43e8d8 + index)` 99; 4-case `switch` on size 40 (95 B,
// jump table still calling `CreatePalette2` out of line, 0x1d3f0 76); diag `/O1` 94 (35 B, 0x1d3f0 91). Body unchanged.
// GA32 (12 real + 1 diag fast trials with 0x1d3f0 and file peers; control 99 at 30 B, 0x1d3f0 76): `__stdcall` 99,
// `__cdecl` 99, `__stdcall` without `noinline` 99 (0x1d3f0 75), `dword index` 99, `short index` 96 (33 B, wrong `movsx`),
// `D3DResource **out` 99, moved before `0x158f0` 99, moved after `0x15cd0` 99, `inline` 99 (0x1d3f0 75), 4-entry
// `D3DPALETTESIZE` table (non-const and `const`) 99, `static inline` wrapper 99, diag `#pragma optimize("gty", on)` +
// `auto_inline(on)` 99. `CreatePalette2` stays out of line in every straight-line form; body unchanged.
// M3 lane 3 r320 (h2m fast, 0x1d3f0 in brackets; control 99 (76)): the SDK's force-inline member that returns a
// status code, with the status tested so it can fold: the success test returned directly, `out` passed, 86 at 43 B
// (96); a compare with the OK code 99 (96); the failure test into a local palette with both arms storing `*out` 87 at
// 42 B (77); the status named, then the success test 86 (96); an early `return false` on the failure test 91 at 38 B
// (96). The nested call stays out of line in each.
// M3 lane 8 r249 (fast screen, 0x1d3f0 in brackets; control 99 (77)): `__fastcall` 99 (77); the NULL test as `if
// (palette)` with the success arm first 99 (77); the size read into a local of the SDK's palette-size type 99 (77);
// the result and flag declared ahead of the call 99 (77); `result = palette; created = palette != NULL;` 103 at 26 B
// (96). Reading: retail's inlined body calls the default allocator directly at each site, so the title's
// allocation override (0x12280, its switch folded on the constant attributes) was expanded inside the SDK body
// before that body was expanded here; the SDK call stays out of line in every straight-line form.
// M3 lane GA r37 (11 valid untried fast trials + 2 diag with `0x1d3f0` and file peers; control 99 at 30/95 B, `0x1d3f0`
// 77; body unchanged): 4-case `switch (index)` passing constant `D3DPALETTE_*` literals 53 (76 B, jump table still
// calling `CreatePalette2` out of line), named `bool created = (*out = ...) != NULL` 103 (26 B, `0x1d3f0` 96),
// `((D3DDevice *)g_407488)->CreatePalette` 87 (42 B), 6-entry initialized `D3DPALETTESIZE` table 99, shared template
// tail helper across `0x158f0`–`0x15b10` 103 (breaks `0x158f0`/`9b0`/`a60`), success early return 99, ternary assign
// return 99 (`0x1d3f0` 96), template create wrapper 99, `D3DDevice_CreatePalette != S_OK` with 2-arm tail 99, const fn
// ptr 98, `index >= 0 && index < 6` bounds guard 90 (39 B); diag `/Ob1` 99, scoped `#pragma optimize("t", on)` +
// `auto_inline(on)` + `inline_depth(255)` 99. `D3DDevice_CreatePalette2` (`d3d8ltcg`) stays out of line in
// every non-loop form.
// GB r37 (12 untried fast trials with 0x1d3f0 and file peers; control 99 at 30/95 B, 0x1d3f0 77, body unchanged):
// __fastcall without noinline 99 (0x1d3f0 75), void **out / D3DPalette *&out / struct-wrapped g_43e8d8 / 2D
// g_43e8d8[1][6] / inline size getter / long const index / pre-initialized result+created with 2-arm assign all 99
// (77); D3DDevice::CreatePalette with FAILED/SUCCEEDED + 2-arm tail 87 at 42 B (77, spurious HRESULT padding, not
// kept); if (out) guard 96 (33 B); index >= 0 ternary guard 95 (34 B). CreatePalette2 stays out of line in every form.
// M3 lane 7 r242 (reduced-image screen with 0x1d3f0; control 99 (77)): the SDK's status-returning entry tested for
// failure and both arms setting the result and flag 87 at 42 B (77); the failure test with an early `*out = NULL;
// return false;` 87 (77); the success test with the result and flag preset and one arm 78 at 50 B (72: the gain is the
// status code's `setne; dec; test 0x8007000e` padding, not retail's code); the device-pointer C entry with the failure
// test 87 (77); the size named as the SDK's palette-size type after the result and flag declarations 99 (77). Reading:
// the out-of-line library copy here already holds the allocation override folded to the default allocator (as retail's
// inlined body), and the matched 0x158f0/0x159b0/0x15a60 get the texture call inlined from a library member the build
// links as an object, while the palette member is the one pulled from the library; the call is kept out of line by the
// link-wide inlining limit, not by this source (blocked by the build's library member handling).
// M3 lane 5 r260 (fast, 0x1d3f0 in brackets; control 99 (77)). Diagnostic links: the SDK's palette member linked as an
// object with the other held members, last or after four different members, 99 (77) each, so its link place is not
// the cause; the whole-program inlining threshold raised from the build's value: one to ten steps 99 (77), eleven
// steps and more (up to 69) inline the SDK call with retail's body at 95 B (3 left, the library-call targets) and
// 0x1d3f0 at 65. The call's inline cost sits just above this build's threshold: BLOCKED by the link-wide threshold
// (a build setting; DECOMPILING.md calls its value a sharp optimum for the matched code). Forms: the free override's
// __forceinline declaration dropped 99 (77; both overrides still match); the alloc override's default arm after the
// switch 99 (77); both arms written flag first with the success test first 99 (77); the free override's 0x82 arm
// breaking to the shared default call 99 (0x122c0 10); the alloc override as an if chain 99 (0x12280 30).
// M3 lane 12 r205 (fast screen with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60; control 99 (0x1d3f0 77)). Idea:
// the SDK body's inline cost counts the two overrides expanded in it, and they read the allocator id through the
// address of their attributes argument, which cannot fold on the constant attributes until late. Forms (every one 99
// at 30 B, 0x1d3f0 77, the three texture functions kept): the alloc override's id as `(attributes >> 16) & 0xff` (the
// override still matches); both overrides that way (both still match); both as `(byte)(attributes >> 16)` (0x12280
// 22, 0x122c0 21); both through a by-value copy of the attribute record (both still match); the shift form with the
// free override's 0x82 arm read plainly (both still match); the shift form without the two forced-inline declarations
// (the three texture functions 1 each); the alloc override as an if chain on the shifted id (0x12280 12). So the id's
// spelling does not move the call's inline cost either: still BLOCKED by the link-wide threshold. Side result, kept:
// the free override (0x122c0) matches with its 0x82 arm written plainly (no volatile read, no renamed argument).
// M3 lane 12 r206 (one-file link-time builds of this file with the overrides' file and the SDK library, searching for
// the smallest inlining threshold that expands the SDK call here: with the build's ballast linked in it is 92, the
// full image's figure against the build's 81; without the ballast 72, with a 2,000-function ballast 85, with 18,000
// again 92, so the cost grows with the program up to a plateau). Small-link figures, control 72: both overrides kept
// out of line (diagnostic; fast screen 99, the three texture functions 3 each) 75; both overrides cut down to their
// default call (diagnostic) 72; the alloc or the free override's id as a shift 72 each; no `__forceinline` declarations
// 73: the overrides' text is no part of the cost. Call-site forms: the result stored straight through `out` 72; the
// call inside the NULL test 72; the size read into a local 72; the SDK's status-returning member 72; a retry `while`
// with the call in its condition 72; a constant size (diagnostic) 69; the call in a loop body 47 (GB r16's dead loop)
// and 50 (a one-pass `for`): steering, not kept. Every straight-line form costs the same and only a loop body lowers
// it: still BLOCKED by the link-wide threshold.
// M3 lane 3 r329 (H2M_FAST, 0x1d3f0 in brackets; control 99 (77)): the device-member palette creation with its status
// ignored and `return *out != NULL;` 99 (96); the C-form creation so 99 (96); the success-test macro around the member
// creation 86 at 43 B (96; the status code's padding); `*out = palette; return *out != NULL;` 99 (96); a named
// `created` bool with `*out = created ? palette : NULL;` 93 at 36 B (96). The SDK call stays out of line in each.
// M3 lane 12 r208 (one-file link-time builds as in r206, searching for the smallest inlining threshold that expands
// the SDK call here; small-link control 72, the figure that reads 92 in the full image against the build's 81). Does
// the caller's own call site matter? This function called from a loop in its caller 72, from a nested loop 72: no
// frequency carries across the call. The three texture siblings' SDK call measures 48 at 0x158f0 and 48 at 0x159b0,
// 24 below the palette call, which is why they expand at the build's threshold and this one does not (their SDK
// body is a thin forward to a worker; the palette body holds two allocations, a free and the header fill). Call
// forms: the two-argument creation entry with the status ignored 72; this function static 72; the size through a
// range-tested conditional expression 72. Still BLOCKED by the link-wide threshold: no call-site form outside a loop
// body moves the cost.
// M3 lane GA r46 (12 untried fast trials with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, all 5 peers
// MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body unchanged): `goto done` 99 (77); `goto fail/done` 99
// (77); `bool created = palette != NULL;` with `if (created)` branch for `result` 93 at 36 B (96); `*out = NULL`
// ahead of call + `created` bool 97 at 32 B (77); `D3DDevice_CreatePalette` into local `&palette` with a zero-result success test
// early return 99 (77) and 2-arm tail 99 (77); `IDirect3DDevice8_CreatePalette(D3D__pDevice, ..., &palette)` 2-arm
// tail 99 (77); byte-pointer table arithmetic 99 (77); local table pointer 99 (77); non-const initialized
// `g_43e8d8 = {3,2,1,0,32,64}` 99 (77); struct-returning inline helper 65 at 64 B (96, struct-copy padding, NOT kept);
// 4-case `switch` on size with `__assume(0)` 37 at 95 B (96, jump-table padding, NOT kept). `D3DDevice_CreatePalette2`
// stays an out-of-line call in every form; still BLOCKED by the link-wide threshold.
// M3 lane GB r46 (10 untried fast trials + 1 flag diag with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0,
// all 5 peers MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body unchanged): `*out = palette` before null early
// return 103 (26 B, 0x1d3f0 96); `size != NONE` guard 94 (35 B, 77); unsigned `< 4` bounds guard 94 (35 B, 77);
// 4-arm constant-size if-chain 73 (56 B, 77, still calls `CreatePalette2` out of line); `D3DDevice_CreatePalette` into
// `&palette` with `SUCCEEDED(hr)` 2-arm tail 87 (42 B, 77); `D3DDevice_CreatePalette(..., out)` compared with the success code, early return
// 99 (30 B, 77); 4-entry `long g_43e8d8[4]` 99 (77); `result = palette; created = palette != NULL; if (!created)` 101
// (28 B, 77); `result = NULL; created = false;` ahead of call + single `if (palette != NULL)` arm 90 (38 B, 72,
// non-retail branch padding, NOT kept); `IDirect3DPalette8 **` with success-first flag-first 2-arm tail 99 (77); diag
// `/O2 /G7 /Gr` 99 (77). Still BLOCKED by the link-wide threshold.
// M3 lane 15 r170 (fast, 0x1d3f0 in brackets; control 99 (77)): `out` spelled as an array parameter 99 (77); the store
// and the return as conditional expressions 103 at 26 B (96); a plain store and `return !!palette;` 99 (96); the flag
// set in each arm of the NULL test with one plain store 101 at 28 B (96); the result and flag declared ahead of a named
// size 99 (77). The library call stays out of line in each: still BLOCKED by the link-wide threshold.
// M3 lane 12 r215 (fast screen with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0; control 99 (77)). The
// library copy this build keeps out of line has retail's inlined instructions (the same two allocations, free and
// header words), so the library's version is not the cause. Forms: the call's result as a const pointer local 99 (77);
// one result pointer and `return result != NULL;` 99 (96); the size read through a pointer to its table element 99
// (77); the flag as a byte returned as `created != 0` 79 at 50 B (96: compare padding, not retail's code); `out` as a
// const pointer parameter 99 (77); the table index as unsigned 99 (77). Still BLOCKED by the link-wide threshold.
// M3 lane 16 r218 (fast screen with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60; control 99 (77)): a named flag from the compare,
// then one plain store, 103 at 26 B (96); both arms returning, each with its own store, the size in a functional cast,
// 99 (77); a const size local, result and flag preset, the pointer declared in the if condition 90 at 38 B (72); the
// arms flag first with the test against 0, 99 (77); the flag preset false and set under the test, the call result as
// the stored pointer, 98 at 31 B (77). The SDK call stays out of line in each: still BLOCKED by the link-wide threshold.
// M3 lane GA r57 (12 untried fast trials + 1 diag with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, all 5
// peers MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body unchanged): `created` declared ahead of `result` 99
// (77); all three locals declared uninitialized at top 99 (77); `out[0] = result` 99 (77); unary `if (!palette)` 2-arm
// tail 99 (77); `*out = NULL` after call with success early return 99 (77); single `result` local with 2-arm `if/else`
// 99 (77); `static long g_43e8d8[6]` 99 (77); asymmetric arm order (fail arm flag-first, success arm result-first) 99
// (77); `D3DDevice::CreatePalette(..., &palette) == S_OK` 2-arm tail 99 (77); `IDirect3DDevice8_CreatePalette(..., out)
// == S_OK` direct return 99 (96); `static_cast<D3DPALETTESIZE>` + typedef pointer param 99 (77); `int created` returned
// as `created != 0` 76 at 53 B (96: spurious `test ecx, ecx; setne al; ret 4` compare padding, `CreatePalette2` still a
// call, NOT kept); diag `#pragma inline_recursion(on)` 99 (77). Still BLOCKED by the link-wide threshold.
// M3 lane 12 r220 (fast screen with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60; control 99 (77)): a value-range assumption on
// the index (`(dword)index < 4`) ahead of the table read 99 (77); `index >= 0` assumed 99 (77); the call and both arms
// in a block of their own, result and flag declared outside it, 99 (77); `out` bound to a reference to the caller's slot
// and stored through it 99 (77); the palette pointer declared first and assigned by the call on its own line 99 (77).
// The SDK call stays out of line in each: still BLOCKED by the link-wide threshold. (The three texture siblings read 3
// each on the reduced image in both fast tools while they match in the full build.)
// M3 lane GB r57 (13 untried fast trials with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, all 5 peers
// MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body unchanged): uninitialized 6-entry `D3DPALETTESIZE
// g_43e8d8[6]` 99 (77); `dword g_43e8d8[6]` 99 (77); `(D3DPALETTESIZE)(g_43e8d8[index] & 3)` 96 (33 B, 77);
// `bool created = palette != NULL; result = created ? palette : NULL;` 93 (36 B, 96); pre-init `result = NULL` with
// `if (palette != NULL) result = palette;` and `return result != NULL;` 93 (36 B, 96); success-first `if/else` with
// both arms storing and returning 99 (77); pre-init `result = NULL` + `bool created = palette != NULL; if (created)
// result = palette;` 98 (31 B, 77); `result = palette; bool created = result != NULL; if (!created) result = NULL;`
// 101 (28 B, 77); non-inline static 1-statement pointer leaf and non-inline static bool leaf (testing bottom-up LTCG
// inlining without the table read) 99/99 (77/77); reversed subscript `index[g_43e8d8]` with fail-first / success
// flag-first asymmetric tail 99 (77); `D3DDevice_CreatePalette(..., out)` with `*out == NULL` 2-arm tail 97 (32 B,
// 77); `if (g_43e8d8[index] >= 0)` guard around `CreatePalette2` 87 (42 B, 72: non-retail branch padding, call still
// out of line, NOT kept). Still BLOCKED by the link-wide threshold.
// M3 lane 11 r202 (fast screen with 0x1d3f0, 0x158f0, 0x159b0 and 0x15a60; control 99 (0x1d3f0 77); the three texture
// siblings read 3 each on the reduced image, as before): the store and the return each a conditional on the palette
// 103 at 26 B (96); the result and flag preset with one `if (NULL != palette)` arm 90 at 38 B (72); the size named as
// the SDK's palette-size type with `if (!palette)` 99 (77); `unsigned long index` 99 (0x1d3f0 69 at 181 B: only the
// caller moves); the store through `out[0]` with `return created != false;` 79 at 50 B (96: the flag's compare padding,
// not retail's code). The SDK call stays out of line in each: still BLOCKED by the link-wide threshold.
// The library creation stays out of line. Testing its allocation-failure status with caller/local output 99/99,
// separate null exit 103, selected output 99, two values at a shared store 99. Failure predicate across the
// handoff 86, failure flag set in both arms 77, failure read from the committed slot 99. Testing the Win32
// error code directly or with a separate null exit 89/87. NOT kept: the 77 adds repeated test/sete tails
// and ret 4, and the caller rises from 77 to 96.
// Byte return with the existing handoff 99, pointer published before the byte test 103, literal byte exits 99,
// byte carried to the shared store 99. SDK severity to byte 84, low success code to byte 89, signed byte 99,
// Win32 BOOL 98. Boolean low-code results with direct output 90, staged success exit 81. NOT kept: the 81
// adds 18 bytes of status handling and still has all 34 differing instruction lines and the out-of-line creator.
// Specializing the 256-entry creation scored 95, using the SDK output path for the full size or the
// dynamic size 64/63, and using it for both sizes 52. A direct caller-slot-three lookup scored 59,
// specializing the largest and smallest capacities 90. Allocation failure classified by status
// facility scored 83 through caller output and 81 through a local. NOT kept: the 52 adds dispatch
// and HRESULT handling. All 34 instruction rows still differ and the library creator stays a call.
// M3 lane GC r1 (11 untried fast trials with 0x1d3f0 at 77 and all 5 matched peers 0x12280, 0x122c0, 0x158f0, 0x159b0
// and 0x15a60 MATCH; control 99 at 30/95 B; body unchanged): `D3DResource *` and `void *` locals 99/99 (77/77);
// single pointer local with `created = true; if (result == NULL) created = false;` 104 at 25 B (77); store-then-two-returns
// 103 at 26 B (96); pre-NULL `D3DDevice_CreatePalette == 0` early return 99 (77); `!= 0x8007000e` ternary store
// 93 at 36 B (96); ternary `result` local 103 at 26 B (96); `const` size/pointer/flag locals 93 at 36 B (96);
// `g_43e8d8[index & 7]` 96 at 33 B (77); whole-body `if (out != NULL)` guard 92 at 37 B (77); `(dword)size <=
// (dword)3` (32 entries) ternary guard 94 at 35 B (77). `D3DDevice_CreatePalette2` stays an out-of-line call in every
// trial (still BLOCKED by the link-wide inlining threshold).
// M3 lane 1 r207 (H2M_FAST with 0x1d3f0 and the five matched peers, all MATCH each run; control 99 at 30/95 B, 0x1d3f0
// 77): result and flag preset and then set again in both arms of an `if/else` 99 (77); result and flag preset with two
// separate ifs (`if (palette != NULL) result = palette; if (result != NULL) created = true;`) 99 (77); a `char` index
// 96 at 33 B (0x1d3f0 84) and an `unsigned char` index 96 at 33 B (84), both only adding a byte extend; the table
// entry read into a plain `long size` local 99 (77); a `long const *` pointer to the table indexed by `index` 99 (77).
// Repeats of listed forms gave the listed scores (ternary flag store 93, conditional declaration 99, preset flag
// cleared on NULL 104). The SDK's palette call stays out of line in every trial: still BLOCKED by the link-wide
// inlining threshold.
// M3 lane GC r4 (11 compiled untried fast trials with 0x1d3f0 77 and all 5 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0 and 0x15a60 MATCH; control 99 at 30/95 B; body unchanged): `int g_43e8d8[6]` 99 (77), `long const &size_ref`
// 99 (77), a reference-to-slot 2-arm store 103 (26 B, 77), asymmetric preset `created = false` / `result = NULL`
// / `result = palette; created = true` tails 99/99/99 (77), `bool failed = (palette == NULL)` single-`if` `!failed` 88
// (41 B, 0x1d3f0 96, non-retail padding, NOT kept), a size-enum pointer read of `g_43e8d8 + index` success-first tail
// 99 (77), `if (index >= 0)` branch around call 95 (34 B, 77), `extern "C"` linkage across both TUs 99 (77), and
// a size-enum cast through `unsigned int` with a const palette pointer 99 (77). The palette create call stays an
// out-of-line call in every straight-line form: still BLOCKED by the link-wide inlining threshold.
// M3 lane 14 r200 (H2M_FAST with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, the five peers MATCH each run;
// control 99 (0x1d3f0 77)). The function's translation unit as the cause: the body moved into the allocation
// overrides' file (same flags) after the free override 99 (77), ahead of the allocation override's declaration 99
// (77); moved into the caller's file ahead of 0x1d3f0 (diagnostic of placement, that file's flags) 99 (77), there
// without the separate noinline declarations 99 (77; it stays out of line in that file too); the noinline
// declaration here moved below the definition 99 (77). The SDK call stays out of line wherever the body sits: still
// BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane GA r72 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 10 matched peers MATCH throughout;
// control 99 at 30/95 B; body unchanged): `D3D__pDevice->CreatePalette(..., out)` + `return *out != NULL;` 99 (96);
// `D3D__pDevice->CreatePalette(..., &palette)` with 2-arm tail 99 (77); `static D3DPALETTESIZE const *const` alias 99
// (77); byte-offset `(index << 2)` table read 99 (77); preset `result`/`created` with `if (D3DPalette *palette = ...)`
// early success return 99 (77); 4-case `switch (index)` setting one `D3DPALETTESIZE` local with `__assume(0)` and a
// single create call 42 at 95 B (96, jump-table padding, create still out of line, NOT kept); `g_43e8d8[index & 3]` 96
// at 33 B (77); 4-way nested ternary size chain with single create call 71 at 56 B (77, branch padding, create still
// out of line, NOT kept); direct `*out = D3DDevice_CreatePalette2(...)` with `if (*out == NULL) return false; return
// true;` 103 at 26 B (96); `bool failed = !palette;` with ternary `*out` and `return !failed;` 86 at 43 B (96, compare
// padding, NOT kept). `D3DDevice_CreatePalette2` stays out of line in every non-loop form; still BLOCKED by the
// link-wide inlining threshold.
// M3 lane GC r9 (11 compiled untried fast trials with 0x1d3f0 at 77 and all 10 matched peers MATCH throughout;
// control 99 at 30/95 B; body unchanged): `*out = NULL` ahead + `if (palette) { *out = palette; return true; } return
// false;` 99 (77); `bool created = false; *out = NULL;` ahead + single `if (palette)` arm 94 at 35 B (77); both arms
// storing `*out` + `return result != NULL;` 99 (96); asymmetric `result = palette; created = false;` with 2-arm
// override 99 (77); store-only `if (out != NULL) *out = result;` 96 at 33 B (77); the out-parameter create call with a
// success-code test and `*out != NULL` 99 (77); the out-parameter create through the device method with a success test
// and an explicit `*out = NULL` 87 at 42 B (77, status-code padding, NOT kept); the create call through a function
// reference 98 at 31 B (77); the device pointer read into a local with a negative-status two-arm tail 87 at 42 B (77,
// status-code padding, NOT kept); `if (index >= 0 && index < 4)` around create 90 at 39 B (77, bounds padding, NOT
// kept); empty `throw()` spec 99 (77). The palette create call stays out of line in every straight-line form; still
// BLOCKED by the link-wide threshold.
// M3 lane 6 r293 (H2M_FAST with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0; control 99 (77), the five peers
// MATCH each run): the size read through a size-typed pointer to the table 99 (77, same code); the call's result kept in
// the result local with a false flag set true under its NULL test 98 at 31 B (77); a NULL arm storing NULL and returning
// false ahead of the success store and `return true` 103 at 26 B (77); the index read as a dword 99 (77); the result
// and flag preset (flag first) with one success arm 90 at 38 B (72: padding, the form lane 11 r202 recorded). The library
// call stays out of line in each: still BLOCKED by the link-wide inlining threshold (a build setting).
// M3 lane GB r74 (12 untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged): the
// table declared as a const array of the format type 99 (77); the format as a `3 - index` formula (diagnostic, no
// table load) 99 (0x1d3f0 98); the create call spelled three other ways (the plain call, the device's C call and the
// method call), each ignoring the result code, with the 2-arm tail 99/99/99 (77 each); the plain call testing its
// result code for success and the palette for NULL with the 2-arm tail 99 (77); the method call with an early return
// on a failed result code 99 (77); one shared 4-caller `__forceinline` finish helper across `0x158f0` to `0x15b10` 99
// (77, all three texture siblings MATCH); an index-taking `__forceinline` wrapper 99 (77); `if ((*out = ...) == NULL)
// return false;` 103 (26 B, 0x1d3f0 96); comma-expression `return (*out = ..., ...)` arms 103 (26 B, 77); an
// `(index >= 0) ? ... : NULL` ternary around the call 95 (34 B, 77, a guard retail does not have). The create call
// stays an out-of-line call in every non-loop form; still BLOCKED by the link-wide inlining threshold.
// M3 lane 3 r358 (H2M_FAST with 0x1d3f0 and the eight matched peers 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60,
// 0x15b70, 0x15c90 and 0x15cd0, all MATCH each run; control 99 at 30/95 B, 0x1d3f0 77). Source position as the cause:
// this body moved to the end of the file 99 (77), ahead of 0x158f0 99 (77), between 0x15b70 and 0x15c90 99 (77); the
// header-setup declaration moved ahead of this body 99 (77); `return created == true;` 78 at 51 B (96: compare
// padding, not retail's code, NOT kept). The SDK call stays out of line wherever the body sits in its file: still
// BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane GC r15 (10 untried fast trials + 1 flag diag with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH unless noted; control 99 at 30/95 B; body unchanged):
// inline struct constructor wrapper 99 (77); inline struct member method wrapper 99 (77); `__assume((dword)size <= 3)`
// on loaded size 99 (77); `D3D__pDevice` non-null guard 81 at 47 B (97, guard padding, NOT kept); 4-case `switch` on
// table value with `default: NULL` 40 at 95 B (77, jump-table padding, NOT kept); shared plain `inline` 4-caller
// template finish helper 103 at 26 B (96, breaks 0x158f0/9b0/a60); `if (out) ... else if (result) Release` 81 at 47 B
// (77, guard padding, NOT kept); ternary `index < 0 ? 0 : index` clamp 89 at 40 B (77, clamp padding, NOT kept);
// `D3DResource *` cast chain 99 (77); nested scopes with local `dest` alias 99 (77); diag `/O2 /Ot /Ob2 /G6 /Gr` 99
// (77). `D3DDevice_CreatePalette2` stays out of line in every non-loop form; still BLOCKED by the link-wide threshold.
// M3 lane 3 r360 (H2M_FAST with 0x1d3f0 and 0x158f0; control 99, 0x1d3f0 77): the library's palette call redeclared
// here with `__forceinline` 99 (77; it compiles, nothing moves); redeclared `inline` 99 (77); the call assigned inside
// the NULL test 99 (77); both noinline declarations of this function dropped (diagnostic: this body then expands into
// 0x1d3f0, 173 B there, 75) 99, the library call still a call at the caller's site too; a `short` index 96 at 33 B (77,
// only a sign extension added). Reading: the build links the texture members of the SDK's library as objects ahead of
// the libraries, while the palette member is left to the library, and only the listed members expand here; the list
// lives in the build tool, so this stays BLOCKED by the build's member list, not by this body.
// M3 lane 15 r201 (H2M_FAST with 0x1d3f0; control 99 (77)): a linker include directive for the SDK symbol ahead of
// this body (diagnostic) 98 at 31 B (77); the tail as `*out = palette ? palette : NULL; return palette != NULL;` 99
// (96); the result and flag declared ahead of the call 99 (77). Diagnostics, not kept: an empty counted loop ahead of
// the call expands the SDK body as retail (95 B, 3 on the reduced image from library addresses only), as the
// once-through loop around it does, so the site sits exactly one rating level too cold; the SDK's palette member
// linked as an object (a build-side diagnostic run, three link positions) 99 each, still a call, so the build's member
// list is not the blocker; the title's free or allocation override cut to its default call 99 each. The sibling
// texture creates expand their SDK call at the same entry-block site; the palette callee's cost is what differs.
// M3 lane GD r20 (12 untried fast trials + 1 pragma diag with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body
// unchanged): `g_43e8d8` defined below `0x15b10` 99 (77); `__forceinline` `D3DPALETTESIZE const *` helper 99 (77);
// plain `inline` and `__forceinline` `(D3DPALETTESIZE, D3DPalette **)` helpers 99/99 (77/77); `D3DDevice_CreatePalette`
// into `out` with `hr < 0` early return 87 at 42 B (77, status padding, NOT kept); into `&palette` with `hr == 0`
// early return 99 (77); `(unsigned long)index` subscript cast 99 (77); early `!out` return 82 at 47 B (97, guard
// padding, NOT kept); ternary `result` + `(bool)(palette != 0)` 103 at 26 B (96); plain non-template `inline` finish
// helper 99 (77); early `index < 0 || index >= 4` return 81 at 48 B (77, bounds padding, NOT kept); local `device` +
// `IDirect3DDevice8_CreatePalette == S_OK` direct return 99 (96); diag scoped `#pragma optimize("s", on)` 94 at 35 B
// (96). `D3DDevice_CreatePalette2` stays out of line in every non-loop form; still BLOCKED by the link-wide threshold.
// M3 lane GA r85 (10 untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0, 0x159b0,
// 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged): `unsigned short index`
// across both TUs 96 at 33 B (77, adds `movzx`); static `__forceinline` struct method creator 99 (77); `union` raw-dword
// NULL test 99 (77); pre-NULL `D3DDevice_CreatePalette` with `hr < 0 || palette == NULL` 2-arm tail 83 at 46 B (77,
// spurious status padding, NOT kept); success-first `goto store` 99 (77); pre-NULL `D3DDevice_CreatePalette` success
// early return 99 (77); `long const (&sizes)[6]` reference 99 (77); 2-arg `(table, index)` `__forceinline` creator helper
// 99 (77); pre-NULL `IDirect3DDevice8_CreatePalette` NULL early return 103 at 26 B (77); `long const *entry = &g_43e8d8[0]`
// with preset `result`/`created` and flag-first success arm 99 (77). `D3DDevice_CreatePalette2` stays out of line in
// every non-loop form; still BLOCKED by the link-wide inlining threshold.
// M3 lane 1 r220 (H2M_FAST with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0; control 99 at 30 B, 0x1d3f0
// 77; the five peers MATCH each run): the palette pointer `const` 99 (77); declared `register` 99 (77); `*out =
// palette; return !!palette;` 99 (96); a bool from the compare picking `*out = palette` or `*out = NULL` 93 at 36 B
// (96, compare padding); `*out = NULL;` then `if (palette) *out = palette;` and `return palette != NULL;` 95 at 34 B
// (77, padding). The SDK call stays out of line in each: still BLOCKED by the link-wide inlining threshold.
// M3 lane GA r88 (12 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged):
// inline out-store helper 99 (77); single `result` local initialized by create call with 2-arm `created` 101 at 28 B
// (96); anonymous-namespace `__forceinline` ref-out helper 99 (77); non-static `__forceinline` struct method holding
// `out` 99 (77); `IDirect3DDevice8_CreatePalette` `hr == 0 && palette != NULL` 2-arm tail 99 (77);
// `D3D__pDevice->CreatePalette` `hr != S_OK || palette == NULL` 2-arm tail 99 (77); 6-element struct array `g_43e8d8`
// 99 (77); preset `created`/`result` with success-first flag-first 2-arm override 99 (77); C++-style cast ref to
// table slot 99 (77); `(dword)palette == 0` test 99 (77); comma-evaluated `size` arg 99 (77); `const` `== NULL`
// ternary `result`/`created` locals 103 at 26 B (96). `D3DDevice_CreatePalette2` stays an out-of-line call in every
// straight-line form; still BLOCKED by the link-wide inlining threshold.
// M3 lane 15 r204 (fast screens with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0; control 99 at 30 B,
// 0x1d3f0 77; the five peers MATCH each run): the create call assigned to `*out` inside a `? true : false` return 103
// at 26 B (96); `*out = palette;` with `return palette ? true : false;` 103 at 26 B (96); `*out = NULL;`, `if (palette)
// *out = palette;` and `return *out != NULL;` 95 at 34 B (77, compare padding); `if ((*out = ...) == NULL) return
// false; return true;` 103 at 26 B (96); `created = palette != NULL; *out = created ? palette : NULL;` 93 at 36 B (96,
// compare padding, a steering form). The SDK's palette-creation call stays out of line in each: still BLOCKED by the
// link-wide inlining threshold.
// M3 lane GB r89 (11 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged):
// `enum` index param across both TUs 99 (77); `long const index` + `D3DPalette **const out` + `extern long const
// g_43e8d8[6]` 99 (77); two-arm `if (created) { result = palette; } else { result = NULL; }` 93 at 36 B (96, compare
// padding, NOT kept); `IDirect3DDevice8_CreatePalette` pure `hr == 0` 2-arm tail 99 (77); two `CreatePalette2` call
// sites in an `if/else` 97 at 32 B (77); Yoda `NULL == palette` + incomplete `extern long g_43e8d8[]` 99 (77);
// `__forceinline` template `(D3DPALETTESIZE, T **)` creator 117 at 12 B (77, tail-called); assign `result` in `if`
// with preset `created = false` + explicit `else result = NULL` 94 at 35 B (77, compare padding, NOT kept); RAII
// member-initializer-list struct + `operator bool()` 99 (77); signed `(long)palette != 0` 2-arm tail 99 (77);
// `__thiscall` method on a palette-slot struct across both TUs 99 (77). `D3DDevice_CreatePalette2` stays out of line
// in every non-loop form; still BLOCKED by the link-wide inlining threshold.
// M3 lane GA r93 (10 compiled untried fast trials + 1 flag diag with 0x1d3f0 at 77 and all 8 matched peers 0x12280,
// 0x122c0, 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body
// unchanged): plain `inline` index creator helper 99 (77); two-level plain `inline` size+alloc chain 99 (77);
// table-struct member creator method 99 (77); `D3DDevice::CreatePalette(..., out) == 0` 2-arm flag tail 99 (77);
// `IDirect3DDevice8::CreatePalette` static call 2-arm tail 99 (77); `inline` `(size, bool *)` ptr-returning helper 99
// (77); `__forceinline` struct-returning helper 65 at 64 B (0x1d3f0 96, struct-copy padding, NOT kept); `const` ternary
// `result` local with `return result != NULL;` 99 (96); `int index` across both TUs 99 (77); typedef `D3DPALETTESIZE
// const *` + preset 2-arm override 99 (77); diag `/O2 /Ob2 /Oa /Gr` 99 (77). `D3DDevice_CreatePalette2` stays out of
// line in every straight-line form; still BLOCKED by the link-wide inlining threshold.
// M3 lane GC r29 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged):
// named-namespace `inline` value-returning creator 99 (77); template table-reading creator 101 at 28 B (77); functor
// struct `operator()` 99 (77); member-initializer-list handle struct + plain 2-arm tail 99 (77); shared 4-caller plain
// `static inline` `void *` finish helper across `0x158f0`-`0x15b10` 99 (77, all 3 texture siblings MATCH); local
// 2-field `{ ptr, ok }` state struct 99 (77); overloaded `static inline` `long`/`D3DPALETTESIZE` creators 99 (77);
// diagnostic `switch (palette != NULL)` 65 at 64 B (77, branch padding, NOT kept); `((IDirect3DDevice8 *)D3D__pDevice)`
// cast ignoring `HRESULT` + 2-arm tail 99 (77); `CreatePalette2` passed straight into plain `static inline` finish
// helper 99 (77). `D3DDevice_CreatePalette2` stays out of line in every non-loop form; still BLOCKED by the link-wide
// inlining threshold.
// M3 lane GA r96 (11 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH unless noted; control 99 at 30/95 B; body unchanged): a local class
// static creator method, a size cast with a reference to the out slot, a union view of the slot, globally qualified
// names inside a local struct method, a template creator, a pointer-to-array helper, a preset result with a flag-first
// two-arm override, a struct view of g_43e8d8, and asymmetric arms all stay 99 (0x1d3f0 77); the creator call with a
// status test and a two-arm tail is 87 at 42 B (spurious status padding, NOT kept); a shared four-caller finish helper
// is 103 and breaks 0x158f0/0x159b0/0x15a60. The creator call stays out of line in every straight-line form; still
// BLOCKED by the link-wide threshold.
// M3 lane GC r33 (11 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged): specialized
// class template creator, nested-namespace inline creator, typedef 6-element array-ref creator, struct `operator
// D3DPalette *()`, struct void `create(index)` method, plain `inline` dual-ref finish helper, struct-member out-slot
// write, `const`-method holder, 3-level plain `inline` chain, and non-inline static table-reading leaf all stay 99
// (30/95 B, 0x1d3f0 77); `D3DDevice_CreatePalette` with `(hr | (palette == NULL)) != 0` is 78 at 51 B (0x1d3f0 77,
// spurious status-code padding, call still out of line, NOT kept). `D3DDevice_CreatePalette2` stays an out-of-line call
// in every non-loop form; still BLOCKED by the link-wide inlining threshold.
// M3 lane GC r35 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged): static
// `D3DDevice::CreatePalette` member-function pointer 84 at 45 B (0x1d3f0 98, indirect-call/status padding, NOT kept);
// function template `create_palette_idx_t<D3DPalette>(index)` 106 at 23 B (77); two-phase `NULL` init with per-arm
// `*out` stores 97 at 32 B (77); pointer-add `*(sizes + index)` with `D3DDevice_CreatePalette(sz, out)` early-return
// 103 at 26 B (77); out-ref `{ palette, created }` factory, local `union { ptr; raw; }` slot, local `D3D__pDevice` +
// `IDirect3DDevice8_CreatePalette` `hr == S_OK` 2-arm tail, single-inheritance holder struct, `const &` index + out-ref
// helper, and `D3DPalette *` return with `bool &` output all stay 99 (30/95 B, 0x1d3f0 77). `D3DDevice_CreatePalette2`
// stays out of line in every straight-line form; still BLOCKED by the link-wide inlining threshold.
// M3 lane GC r37 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged): non-type
// template array-ref creator 101 (28 B, 77); void pointer-output commit helper 103 (26 B, 77); `D3DDevice::CreatePalette`
// (static_cast pointer-add) and `D3DDevice_CreatePalette` into `out` with `*out` 2-arm tail 97/97 (32 B, 77, spurious
// `*out` reload, NOT kept); default-arg table helper, reference-member holder struct, `D3DPalette *&` finish helper,
// derived static-policy creator struct, `union { long; dword; }` index subscript, and `D3DDevice_CreatePalette` `hr ==
// S_OK && palette != NULL` 2-arm tail all stay 99 (30/95 B, 77). `D3DDevice_CreatePalette2` stays out of line in every
// straight-line form; still BLOCKED by the link-wide inlining threshold.
// M3 lane GA r103 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH unless noted; control 99 at 30/95 B; body unchanged):
// `__declspec(nothrow)` redeclaration of `D3DDevice_CreatePalette2`, ternary comma return, `__forceinline` all-in-one
// creator/commit helper, `D3DDevice &` `CreatePalette` ignoring `HRESULT`, and function-local `static const` size table
// all stay 99 (30/95 B, 77); RAII destructor slot-commit stays 99 (30/95 B, `0x1d3f0` 68 at 181 B); plain `inline`
// template `(D3DPALETTESIZE, T **)` 117 (12 B, tail-called, 77); direct `SUCCEEDED(D3DDevice_CreatePalette(...))` 2-arm
// tail 87 (42 B, 77, spurious status padding, NOT kept); `long const &index` across both TUs 97 (32 B, `0x1d3f0` 84,
// NOT kept); combined `g_43e8a8`/`g_43e8d8` struct 99 (77, breaks 3 texture peers' global target verification).
// `D3DDevice_CreatePalette2` stays out of line in every straight-line form; still BLOCKED by the link-wide threshold.
// M3 lane GC r41 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH, 0 caveats; control 99 at 30/95 B; body unchanged):
// `extern "C" long g_43e8d8[6]`, `friend inline` creator, `operator[]` size view, `mutable` `const`-method holder with
// `operator->`, `const_cast`/`static_cast` table pointer, and `operator->` out-slot proxy all stay 99 (30/95 B, 77);
// non-type `template <int N>` table-ref creator 101 (28 B, 77); `explicit` ctor `{ ptr, ok }` commit 94 (35 B, 77,
// compare padding, NOT kept); `D3DDevice_CreatePalette` `hr >= 0 && palette != NULL` 2-arm tail 83 (46 B, 77, spurious
// status padding, NOT kept); 1-bit `bool created : 1` bitfield flag 77 (52 B, 0x1d3f0 96, bitfield-mask padding, NOT
// kept). `D3DDevice_CreatePalette2` stays out of line in every straight-line form; still BLOCKED by the link-wide
// inlining threshold.
// M3 lane 8 r295 (reduced-image screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70; control
// 99 at 30/95 B, 0x1d3f0 77). Forms in the two allocation overrides, whose expanded bodies count in the SDK call's
// inline cost: the free override's last call as an explicit `default:` arm 99 (0x122c0 MATCH); the alloc override's
// `default:` arm first 99, its voice arm first 99 (0x12280 MATCH each); the alloc override as an if chain on a named
// id 99 (0x12280 12), that with the free override's `default:` arm 99 (0x12280 12). The SDK call stays out of line in
// each. Body unchanged; still BLOCKED by the link-wide inlining threshold.
// M3 lane GC r49 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats; control 99 at 30/95 B; body
// unchanged): global-qualified inline table creator, pointer-to-member size read, ref-returning size helper, file-scope
// `static long const *const` table pointer, and an inline commit helper taking the palette pointer by reference all
// stay 99 (30/95 B, 0x1d3f0 77); the palette-creation wrapper with a success-code test `&& *out != NULL` as a 2-arm
// tail 97 (32 B, 77); template `static_cast` size helper 94 (35 B, 77, cast helper stays out of line); the
// palette-creation method called straight on `g_407488` with a failure-status 2-arm tail, and the same call through
// the device pointer with a success-status early return, 87/87 (42 B, 77, spurious status-code padding, NOT kept);
// 2-element `{ NULL, palette }` array select 76 (53 B, 0x1d3f0 96, array-select padding, NOT kept). The
// palette-creation wrapper stays out of line in every straight-line form; still
// BLOCKED by the link-wide inlining threshold.
// M3 lane GC r51 (11 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged):
// a local slot proxy with `operator=` returning `bool`, a local pointer-to-array dereference on `g_43e8d8`, a plain
// `inline` commit helper taking a `const` pointer reference and `bool &`, two sequential `if/else` assignments for
// `result` and `created`, a size-entry struct with a `const` getter method, a derived class writing through a base
// out-pointer field, and an anonymous-namespace plain `inline` all-in-one helper all stay 99 (30/95 B, 0x1d3f0 77);
// a non-type function-pointer template creator (`__forceinline` or plain `inline`) 106/106 (23 B, 77, outlines);
// `D3DDevice &` `CreatePalette` with `SUCCEEDED(hr) && palette != NULL` two-arm tail 83 (46 B, 77, spurious
// status-code padding, NOT kept); a plain `inline` pair-returning factory on the returned pointer 65 (64 B, 0x1d3f0
// 96, struct-copy padding, NOT kept). `D3DDevice_CreatePalette2` stays out of line in every straight-line form; still
// BLOCKED by the link-wide inlining threshold.
// M3 lane GC r53 (10 compiled untried fast trials with 0x1d3f0 at 77 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B; body unchanged):
// passing the palette creator into a slot-holding struct's member method, an inline creator overloaded on the
// output pointer type, the device's palette creation call with a named `bool` success-test local and 2-arm tail, an inline
// helper taking a 6-element table reference and `bool &`, a copy-constructed handle wrapper, a conversion-to-`bool`
// two-arm commit struct (0x1d3f0 68 at 181 B), a binding struct's `const` member method (0x1d3f0 68 at 181 B), and a
// plain `inline` store-and-return-pointer helper (0x1d3f0 96) all stay 99 (`30/95 B`); a pointer-to-member-function
// creator call 98 (`31 B`, 0x1d3f0 77); a traits-delegated class template creator 124 (`5 B`, tail-called, 0x1d3f0 77).
// The palette creator stays out of line in every straight-line form; still BLOCKED by the link-wide threshold.
// M3 lane 6 r305 (fast screens with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0; control 99 at 30 B,
// 0x1d3f0 77; the five peers MATCH each run): the create call inside a C++ try block with a catch-all arm
// (diagnostic) 69 at 60 B (0x1d3f0 95: the handler frame's padding, the call still out of line); inside a structured
// exception block (diagnostic) 64 at 119 B (95: the same); the success test also reading the new header's first word
// 94 at 35 B (77); the success test also comparing the SDK's size getter with the requested size 83 at 44 B (72: a
// second SDK call, the create still out of line); result and flag preset to the success values with one NULL arm and
// the size read as `*(table + index)` 99 (77, same code). The create call stays out of line in each, an exception
// region around the site included: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 16 r253 (fast screens with 0x1d3f0 at 77; the texture peers need 0x12280 and 0x122c0 in the reduced
// image to read MATCH; control 99 at 30/95 B; body unchanged): the creation in an `if` with the palette declared in
// its condition and a return per arm 99 (same code); the creation stored straight through the out-pointer and that
// tested 103 (26 B); the result and flag preset to the failure values with one success arm 99 (same code); the
// failure written as an early return 103 (26 B); both outputs as conditional expressions 103 (26 B). The creation
// stays out of line in each: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 2 r213 (reduced-image screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six
// peers MATCH each run; control 99 at 30/95 B, 0x1d3f0 77): `__assume` on the index below the table's six entries 99;
// the output written through a reference to the caller's slot 99; the palette pointer declared bare and assigned by the
// call 99; the table entry read into a `long` size local 99; the output parameter declared as a
// const pointer to the palette pointer 99 (all 77, same code). The creation stays out of line in each: still
// BLOCKED by the link-wide inlining threshold.
// Body unchanged.
// M3 lane 6 r307 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70; control 99
// at 30/95 B, 0x1d3f0 77; the six peers MATCH each run): the device's palette creation wrapper with its success test
// as the return 86 at 43 B (0x1d3f0 96: status-code padding, the call still out of line); that wrapper compared with
// the success code 99 (96); the pointer assigned inside the test with a store and return per arm 99 (77, same code);
// the failure arm reached by a goto 103 at 26 B (77); a named flag from the NULL test and the store as a conditional
// expression on it 93 at 36 B (96). The creation stays out of line in each: still BLOCKED by the link-wide inlining
// threshold. Body unchanged.
// M3 lane 3 r373 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77): the palette pointer declared const 99; the palette held as the
// device interface type 99; the size named as the SDK's palette-size type ahead of the call 99; the flag declared
// ahead of the result 99; the index parameter declared const 99 (all 77, same code). The creation stays out of line
// in each: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 14 r218 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77). Retail's image holds no out-of-line copy of the SDK palette
// creation (its header allocation appears once, here). Forms: the output as `palette ? palette : NULL` and the
// result as `palette != NULL` 99 (0x1d3f0 96); the palette declared in the if condition with a store and return per
// arm 99 (77); the size table read through a typed const pointer 99 (77); the flag and result preset false and NULL
// with one success arm 90 at 38 B (72: the gain is two saved registers' pushes, not retail's inlined body; the flag
// is set by an if, and its direct form below does not hold the gain); the flag as `palette != NULL` with the store as
// a conditional expression on it 93 at 36 B (96). The creation stays out of line in each: still BLOCKED by the
// link-wide inlining threshold. Body unchanged.
// M3 lane 14 r219 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77): the result and flag declared ahead of the call 99 (77); each arm
// setting the flag before the result 99 (77); the flag set in an if/else and the store as a conditional on it 93 at
// 36 B (96, padding as before); the store in each arm of a `palette != NULL` test and `return palette != NULL;` 99
// (96); the call's result kept in the result pointer with the flag preset true and cleared on NULL 104 at 25 B (77).
// The creation stays out of line in each: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 15 r216 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77): the output cleared and the flag preset ahead of one success arm 97
// at 32 B (77); the palette pointer initialised NULL and then assigned 99 (77); the output as `palette ? palette : NULL`
// and the result read back through it 99 (96); the output written through a reference 99 (96); the size named ahead of
// the call with the result and flag preset and one success arm 90 at 38 B (72: the two saved registers' pushes again,
// as lane 14 r218's 90, not retail's body). The creation stays out of line in each: still BLOCKED by the link-wide
// inlining threshold. Body unchanged.
// M3 lane 2 r219 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77). Status-code tails through the SDK's out-parameter creation: the
// failure test storing the palette and returning false, then the store and `palette != NULL`, 86 at 43 B (77); a flag
// started false and set from the NULL test on success 89 at 40 B (77); the store first, then the failure test and the
// NULL test 77 at 51 B (96); the palette cleared on failure with one store and the NULL test 81 at 48 B (96); a
// failure / NULL / success chain on a flag 88 at 41 B (77). Each gain is the status code's padding (`setne; dec; and`)
// with the creation still out of line, NOT kept: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 3 r378 (fast screens with 0x1d3f0; control 99 at 30/95 B, 0x1d3f0 77): the index parameter as a byte (both
// declarations and the definition) 96 at 33 B (0x1d3f0 84: a zero-extension added); as a signed char 96 at 33 B (84);
// a nothrow declaration of this function in both files 99 (77); the size table's elements unsigned 99 (77); the output
// cleared after the call and set with the flag on success 97 at 32 B (77). The creation stays out of line in each:
// still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 5 r319 (fast screens with 0x1d3f0, 0x12280, 0x122c0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70, the six peers
// MATCH each run; control 99 at 30/95 B, 0x1d3f0 77): the status-returning creation with `bool created =
// SUCCEEDED(hr) && palette != NULL;` and one store 85 at 44 B (77; status-code padding); the status-returning creation
// with nested success and NULL tests and one failure tail 83 at 46 B (77; the same padding); the palette read through
// a const-reference binding of the palette pointer 99 (77); `__assume(out != NULL)` at the top 99 (77); the status-returning creation
// inside a one-pass `do { } while (0)` statement block (the shape of a status-checking statement macro), then the
// two-arm tail, MATCHES (95/95 B; 0x1d3f0 65): the creation expands with retail's body, as in GB r16's dead-loop form.
// Held as a patch, not kept: a one-pass loop that only lifts the call's inline weight. Body unchanged.
// M3 lane 3 r380 (fast screens with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, the five peers MATCH
// each run; control 99 at 30/95 B, 0x1d3f0 77): the size read through a cast to a reference of the palette-size
// type 99; the creation through a local pointer to the SDK creator 98 at 31 B (the creator's address taken, so the
// call takes its size as a pushed argument, still out of line); the index copied into a local slot 99; the result
// and flag held in a two-member local record 99; the failure arm storing the NULL palette itself 99 (all 77). The
// creation stays out of line in each: still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 8 r309 (fast screens with 0x1d3f0, 0x158f0, 0x159b0 and 0x15a60; control 99 at 30/95 B, 0x1d3f0 77): a flag
// started false and set on a non-NULL palette, then `*out = created ? palette : NULL;` 90 at 39 B (96; branch padding,
// creation still out of line); the result as a conditional on the palette and the flag from the result 103 at 26 B
// (96); `return NULL != (*out = palette);` 99 (96); the flag as `!!palette` with the palette cleared when it is false
// 101 at 28 B (77); the result and flag preset with an empty NULL arm and the success arm in the else 99 (77); a
// restrict-qualified `out` does not compile with this compiler. The creation stays out of line in each: still
// BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 16 r266 (fast screens with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, the five peers MATCH
// each run; control 99 at 30/95 B, 0x1d3f0 77). Plain statement blocks (no loop) around the creation: the creation and
// the NULL test in their own braces with the result and flag declared outside 99 (77); the whole body in one block 99
// (77); the early-return tail inside such a block 103 at 26 B (77); the result pointer holding the call with the flag
// set in an if/else 101 at 28 B (96); that inside a block 101 at 28 B (96). A block alone does not lift the call: only
// the one-pass loop form (held) does. Still BLOCKED by the link-wide inlining threshold. Body unchanged.
// M3 lane 3 r382 (fast screens with 0x1d3f0 and the peers; control 99 at 30/95 B, 0x1d3f0 77). Empty compiled-out
// statements (`do {} while (false);`, the release form of a checking statement used elsewhere in the tree) do not lift
// the creation: two at the top 99; one at the top 99; one after the creation 99; one at the top of each NULL-test arm
// 99; one before and one after the creation 99 (all 77). Only the one-pass block around the call itself (held) expands
// it. Still BLOCKED by the creation's inline rating. Body unchanged.
// M3 lane GC r57 (10 compiled untried fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B, 0x1d3f0 77; body unchanged):
// calling the palette creator inside a local struct destructor, a copy constructor, an `operator[]`, a guarded
// constant-bool inline helper, a default-argument inline helper, a single top-level comma chain, and a
// pointer/status union with the out-parameter wrapper all stay `99` (`30/95 B`, `0x1d3f0` `77`); inside `operator
// bool() const` stays `99` (`30/95 B`, `0x1d3f0` `68`); a force-inline function-pointer getter `98` (`31/95 B`, `77`);
// a member-initializer list computing all three fields `101` (`28/95 B`, `96`). The palette creation stays out of line
// in every straight-line form; still BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane 1 r242 (H2M_FAST with 0x1d3f0, 0x158f0, 0x159b0 and 0x15a60; control 99 at 30 B, 0x1d3f0 77; the three
// texture siblings read 3 each on the reduced image as before): the result and flag as two conditional expressions on
// the pointer 103 at 26 B (96); the creation through the device's status-returning inline entry into a local pointer,
// a success-and-pointer test storing the pointer and returning true, else storing it and returning false, 87 at 42 B (77;
// status-code padding); diagnostics re-measured after the program's growth (the inlining limit rises with program
// size): a constant palette size 104 at 25 B (88), the one-pass loop around the call still the only form that expands
// it, 3 at 95 B (65; held, a dead loop). Repeats of listed forms, measured before the note was checked: the flag as
// `palette == NULL ? false : true` with a conditional store 93 (96), the status test and pointer test into one flag
// with one store 85 at 44 B (77), the size through a const reference to its table element 99 (77). Still BLOCKED by the
// link-wide inlining threshold. Body unchanged.
// M3 lane GC r61 (10 compiled untried straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280,
// 0x122c0, 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout; control 99 at 30/95 B,
// 0x1d3f0 77; body unchanged): wrapping the palette creation call in `if (true)`, `switch (1)`, or after a
// forward `goto`, calling it through a union member method, a class-template functor, or a file-local void
// pointer-reference helper, testing a wrapper struct via `operator!` or `operator==`, and committing through an
// `operator<<` sink all stay 99 (30/95 B, 0x1d3f0 77); a CRTP base-template creator gives 93 (36/95 B, 0x1d3f0
// 97: wrapper-object padding, call still out of line, NOT kept). The palette creation stays out of line in every
// non-loop form; still BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane 11 r239 (fast screen with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60 and 0x15b70; control 99 at 30/95 B, 0x1d3f0
// 77; the three texture siblings read 3 on the reduced image unless the allocation and free overrides 0x12280 and
// 0x122c0 are screened with them, then MATCH): a two-entry local array `{ NULL, palette }` indexed by the NULL test
// for the store 80 at 49 B (0x1d3f0 96: selection padding, the call still out of line, NOT kept); the table declared
// again at block scope ahead of the call 99 (77); the NULL test as a relational compare against a null pointer 99
// (77); the two arms as a `switch` on the NULL test 99 (77); the store through `memcpy` 99 (77). The palette
// creation stays out of line in every straight-line form; still BLOCKED by the link-wide inlining threshold. Body
// unchanged at 99.
// M3 lane 6 r319 (reduced-image screen with 0x1d3f0, 0x158f0, 0x159b0, 0x15a60, 0x12280 and 0x122c0, the five matched
// peers MATCH every run; control 99 (0x1d3f0 77)): the SDK's status-returning creation with the flag preset false and
// set by one `if` on success with a non-NULL palette, then one store, 88 at 41 B (77); the store, then the success and
// non-NULL tests returned 78 at 51 B (96: the status code's padding, as r242's 78); the failure test with the flag
// taken from the NULL test in the else arm 88 at 41 B (77); an `__assume` of the index range ahead of the plain body
// 99 (77); the 78 form with the noinline declaration dropped 78 at 51 B (0x1d3f0 96 at 148 B). The SDK call stays out
// of line in each: still BLOCKED by the link-wide threshold. Body unchanged.
// M3 lane GD r72 (10 untried compiled fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats on 0x15b10; control 99 at 30/95 B,
// 0x1d3f0 77; body unchanged): `D3DDevice_CreatePalette` with `FAILED(hr) || palette == NULL` 2-arm tail 83 (`46 B`),
// directly into `out` with `FAILED(hr) || *out == NULL` early return or 2-arm tail 83/83 (`46 B`), `FAILED(hr)` alone
// 2-arm tail via `D3DDevice_CreatePalette` or `IDirect3DDevice8_CreatePalette` 87/87 (`42 B`, all status-code padding
// with creation still out of line, NOT kept); pre-clearing `*out = NULL` ahead of `D3DDevice_CreatePalette2` with
// early return 99 (`30 B`) or preset locals 93 (`36 B`, branch padding, NOT kept); `memset(out, 0, sizeof(*out))` ahead
// of the call 99 (`30 B`); ignoring the `HRESULT` of `IDirect3DDevice8_CreatePalette` or `D3DDevice_CreatePalette`
// with the 2-arm NULL tail 99/99 (`30 B`, all `0x1d3f0` 77). Still BLOCKED by the link-wide inlining threshold. Body
// unchanged at 99.
// M3 lane GC r70 (11 untried compiled fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats; control 99 at 30/95 B, 0x1d3f0 77;
// body unchanged): the device palette create wrapper with a `NULL` device pointer (2-arm tail 99 at 77; direct `out`
// return 99 at 96), a two-level `__forceinline` size-and-create chain 99 (77), a `__forceinline` index-and-flag-pointer
// creator 99 (77), a `__forceinline` dual-output-pointer helper 99 (77), a `long const *` base pointer with a named
// palette size enum and success-first two-return tail 99 (77), `if (palette = ...)` declared in the condition with flag-first single
// exit 99 (77), and `long const` raw table read with a cast to the palette size enum and `!palette` flag-first tail 99
// (77); the palette create call with an out-of-memory status compare and early return 103 (26 B, 77), `hr >= 0` early success 87
// (42 B, 77, spurious status-code padding, NOT kept), and `== S_OK` with preset failure locals 90 (38 B, 72, branch
// padding, NOT kept). The inner palette create helper stays out of line in every straight-line form; still BLOCKED by the
// link-wide inlining threshold. Body unchanged at 99.
// M3 lane GC r72 (12 compiled untried fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0, 0x158f0,
// 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats; control 99 at 30/95 B, 0x1d3f0 77;
// body unchanged): nested 3-arm `SUCCEEDED(hr)` with `D3DDevice_CreatePalette`, two separate failure returns on
// `D3DDevice::CreatePalette`, direct `out` `SUCCEEDED(hr) && *out != NULL` early return via `D3DDevice_CreatePalette`
// or `IDirect3DDevice8_CreatePalette`, and direct `out` `bool created = SUCCEEDED(hr) && *out != NULL` with
// `if (!created) *out = NULL` on `D3DDevice::CreatePalette` all score 83 (`46 B`, `0x1d3f0` 77: status-code padding
// with creation still out of line, NOT kept); nested 3-arm `hr == S_OK` on `IDirect3DDevice8_CreatePalette`, `*(out + 0)`
// with `(unsigned long)index` pointer-add and success-first flag-first tail, advancing a local `D3DPALETTESIZE const *`
// pointer, preset failure locals with success-first 2-arm override, and a file-local `__forceinline` table-index-output
// helper all stay 99 (`30 B`, `0x1d3f0` 77); per-arm `*out` stores with preset `created = false` 97 (`32 B`, 77) or
// preset `created = true` 101 (`28 B`, 77). The palette creation stays out of line in every straight-line form; still
// BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GA r141 (12 compiled untried straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280,
// 0x122c0, 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats; control 99 at
// 30/95 B, 0x1d3f0 77; body unchanged): a file-local plain `inline` four-argument void helper taking table, index,
// output pointer and flag reference, a two-method local struct separating creation and commit, a local struct
// holding a six-entry table reference member, a plain `inline` two-argument `long` table getter with flag declared
// before result, the out-parameter palette creation call with pointer-first non-null and zero-status two-arm tail,
// the device-pointer palette creation call with pointer-first null-or-negative-status two-arm tail, a plain
// `inline` bool helper taking size and slot reference, a local struct storing a `const` palette pointer in its
// constructor with a commit method, a `const` palette pointer declared in the `if` condition with single-exit
// two-arm tail, and a file-local struct static method taking index and slot reference all stay 99 (`30/95 B`,
// `0x1d3f0` 77); a slot reference with preset failure locals and flag-first single success `if` scores 90 (`38 B`,
// `0x1d3f0` 72: branch/push padding, call still out of line, NOT kept); the out-parameter palette creation call
// straight into `out` with pointer-first non-null and non-negative-status early return scores 93 (`36 B`, `0x1d3f0`
// 77: status/reload padding, call still out of line, NOT kept). The palette creation stays out of line in every
// straight-line form; still BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GC r80 (11 compiled untried straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH unless noted, 0 caveats; control 99 at 30/95 B,
// 0x1d3f0 77; body unchanged): the status-returning palette creation with two separate failure exits storing the
// palette pointer scores 82 (`47 B`, `0x1d3f0` 77), a file-local inline bool helper wrapping the status-returning
// palette creation with success-and-non-null two-arm tail scores 83 (`46 B`, 77), testing the status-returning
// palette creation directly for failure in the `if` condition with a two-arm tail scores 87 (`42 B`, 77; all three
// status-code padding with creation still out of line, NOT kept); an `if`-condition palette declaration with preset
// failure locals and a flag-first success arm scores 90 (`38 B`, `0x1d3f0` 72: branch/push padding, call still out of
// line, NOT kept); a shared four-caller void template commit helper taking output and flag pointers scores 98 (`30 B`,
// 77, breaks 0x158f0, 0x159b0 and 0x15a60); a file-local force-inline device-pointer creation helper, two separate
// complementary null/non-null `if` statements without `else`, preset success locals with a flag-first null arm, a
// union overlay view of `g_43e8d8`, and a nested three-arm zero-status check on the device method all stay 99 (`30 B`,
// 77); a `const` conditional result pointer with a `const` flag derived from it scores 103 (`26 B`, `0x1d3f0` 96). The
// palette creation stays out of line in every straight-line form; still BLOCKED by the link-wide inlining threshold.
// Body unchanged at 99.
// M3 lane 3 r386 (fast screens with 0x1d3f0, 0x158f0, 0x159b0 and 0x15a60; control 99 at 30/95 B, 0x1d3f0 77): the
// status-returning creation into a local with a failure arm storing the local and a `palette != NULL` return 86 at 43 B
// (77); the size named in a local of the palette-size type with the non-NULL arm first 99 (77); the result and flag
// preset to the failure values with one non-NULL arm 90 at 38 B (72); the table read through a `long const *` local 99
// (77); the status failure or a NULL palette tested in one condition with a NULL store 83 at 46 B (77). The creation
// stays out of line in each (the shorter scores are status-code padding); BLOCKED by the link-wide inlining threshold.
// Body unchanged at 99.
// M3 lane GD r87 (12 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH throughout, 0 caveats; control 99 at 30/95 B, 0x1d3f0
// 77; body unchanged): either spelling of the platform's palette-create call followed by an empty failure-status test
// and the 2-arm NULL tail, a local device pointer making the same call with the 2-arm NULL tail, late-defined static
// non-inline 3-arg void and 1-arg pointer-returning helpers after `0x15b10`, a local struct pairing a static creator
// method with `operator()`, a file-local inline commit helper taking a ternary pointer argument, a comma expression in
// the `if` condition, and an out-of-memory status compare with the 2-arm tail all stay `99` (`30/95 B`, `0x1d3f0` `77`;
// direct `out` with an empty failure-status test `99` at `0x1d3f0` `96`); a local device pointer making the call with
// a failure-status-or-NULL test, and a `bool` success-status local with `!ok || palette == NULL`, both score `83`
// (`46/95 B`, `0x1d3f0` `77`, status-code padding with creation still out of line, NOT kept).
// Still BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GA r148 (12 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH every run, 0 caveats; control 99 at 30/95 B, 0x1d3f0
// 77; body unchanged): `(unsigned int)` subscript on a `long const *` base pointer with Yoda `NULL == palette`
// flag-first arms, a file-local inline dual-output-pointer helper, a local class with a private palette member and
// `const` commit method, a file-local struct holding a 6-entry table reference member with a `const` create method, a
// local `D3DPalette *`/`void *` union testing `raw == NULL`, an inline early-return commit helper taking the create call
// inline in its argument list, a paired inline pointer-offset size getter and two-arm commit helper, a local wrapper
// struct with `get()`/`valid()` methods, and the device-pointer C palette call with `hr != S_OK` flag-first arms all
// stay `99` (`30/95 B`, `0x1d3f0` `77`); two inline result/flag selector helpers `99` (`30/95 B`, `0x1d3f0` `96`); a
// single-caller template two-arm commit helper `103` (`26/95 B`, `0x1d3f0` `96`); a local `{ D3DPalette *; unsigned int
// ok : 1; }` bitfield pair struct `66` (`63/95 B`, `0x1d3f0` `96`, bitfield padding with creation still out of line, NOT
// kept). Still BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GA r150 (12 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH every run, 0 caveats; control 99 at 30/95 B, 0x1d3f0 77;
// body unchanged): reading the table via an end pointer offset by `-6`, paired file-local inline size-lookup and
// null-test helpers, a typedef pointer declared in a success-first `if` calling an inline allocator helper with per-arm
// returns, a file-local __forceinline 3-arg `(palette, out, bool *)` commit helper, the platform result type with an
// early success return on success with a non-null palette, the platform's palette-create call with a null device
// pointer and success-first per-arm returns, and an anonymous-namespace struct with two `static inline` create/commit methods
// all stay `99` (`30/95 B`, `0x1d3f0` `77`); a slot reference with preset `created = false` and per-arm stores `97`
// (`32/95 B`, `0x1d3f0` `77`); a file-local inline reference-slot early-return helper and comma-assigned size argument
// with per-arm returns `103`/`103` (`26/95 B`, `0x1d3f0` `77`); an `operator,` local sink struct `103` (`26/95 B`,
// `0x1d3f0` `68`); a local constructor-plus-flush-method holder struct `86` (`42/95 B`, `0x1d3f0` `67`, outlined
// constructor padding with creation still out of line, NOT kept). Still BLOCKED by the link-wide inlining threshold.
// Body unchanged at 99.
// F622: The palette creator still stays out of line. Selecting the pointer by the status code's severity bit 70,
// by a success conditional feeding the two-arm tail 76, clearing the caller slot on error severity 77,
// selecting by the zero success code 99. Bitwise success and non-null tests on local / caller output 83 / 75,
// bitwise failure or null 70, exact completion and non-null before publication 93, severity exits 81.
// NOT kept: all 34 rows still differ. Both 70s add 29 bytes of status handling.
// M3 lane GD r92 (10 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH every run, 0 caveats; control 99 at 30/95 B, 0x1d3f0
// 77; body unchanged): a file-local non-inline static full helper, a two-level non-inline static chain, a late-defined
// non-inline static 2-arg bool helper, and `((D3DDevice *)g_407488)->CreatePalette` with an `hr == S_OK` early success
// return all stay `99` (`30/95 B`, `0x1d3f0` `77`); a pre-cleared slot local calling `D3DDevice_CreatePalette` ignoring
// `HRESULT` (`0x1d3f0` `77`), `D3DDevice_CreatePalette` into `out` ignoring `HRESULT` with a flag-only tail (`96`), and
// `if ((*out = D3DDevice_CreatePalette2(...)) != NULL) return true; return false;` (`96`) all score `103` (`26/95 B`);
// pre-cleared `*out` + preset `created = false` + `if (D3DPalette *palette = ...)` single exit `94` (`35/95 B`, `77`,
// branch padding, NOT kept); `D3DDevice_CreatePalette` with `SUCCEEDED(hr)` setting `created = (palette != NULL)` `84`
// (`45/95 B`, `77`) and 3-branch `FAILED(hr)` / `palette == NULL` / success storing `palette` into single-exit
// `result`/`created` `85` (`44/95 B`, `77`, both status-code padding with creation still out of line, NOT kept). Still
// BLOCKED by the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GA r154 (10 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280,
// 0x122c0, 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH every run, 0 caveats; control 99 at 30/95 B,
// 0x1d3f0 77; body unchanged): shifted table pointer `(g_43e8d8 + 1)[index - 1]`, a const palette pointer success-first
// two-arm tail with a late `*out` reference, a file-local inline `(out, palette)` commit helper, a cast device's
// palette creation call with the status compared to the out-of-memory code in a two-arm tail, initializing `result` from the call with an explicit NULL
// store only in the failure arm, and a file-local inline `(size, palette pointer reference)` helper with a functional cast all
// stay `99` (`30/95 B`, `0x1d3f0` `77`); a local struct holding `(index, out)` with a `__forceinline` `const` run
// method `99` (`30/95 B`, `0x1d3f0` `68` at `181 B`); a file-local template `(long, T **)` two-arm helper `124` (`5 B`
// tail-called, `0x1d3f0` `77`); negated `bool created = palette != NULL; if (!created)` assigning `result` `93` (`36 B`,
// `0x1d3f0` `96`, branch padding, NOT kept); assigning a two-argument temporary `{palette, created}` constructor per arm
// `77` (`52 B`, `0x1d3f0` `77`, pair-constructor padding with creation still out of line, NOT kept). Still BLOCKED by
// the link-wide inlining threshold. Body unchanged at 99.
// M3 lane GB r158 (10 untried compiled straight-line fast trials with 0x1d3f0 and all 8 matched peers 0x12280, 0x122c0,
// 0x158f0, 0x159b0, 0x15a60, 0x15b70, 0x15c90 and 0x15cd0 MATCH every run, 0 caveats; control 99 at 30/95 B, 0x1d3f0
// 77; body unchanged): reversed subscript `index[g_43e8d8]`, a file-local inline size-lookup helper feeding the create
// call directly, a local device reference from `g_407488` ignoring `HRESULT` with the two-arm tail, a file-local inline
// helper taking `&g_43e8d8[index]`, a local class with a `static __forceinline` runner taking `(index, out)`, early
// `result`/`created` declarations with `palette = NULL` reassigned before a success-first two-arm tail, failure-first
// `goto` to a single exit with preset `NULL`/`false`, `const` palette with C++ casts and
// success-first per-arm returns, and an anonymous-namespace inline helper taking a `const` reference to the palette
// size all stay `99` (`30/95 B`, `0x1d3f0` `77`); preset `result = palette` cleared under `if (!created)` scores `101`
// (`28/95 B`, `0x1d3f0` `77`). The palette creation stays out of line in every straight-line form; still BLOCKED by the
// link-wide inlining threshold. Body unchanged at 99.
// @retail 0x15b10
bool function_015b10(
	long index,
	D3DPalette **out)
{
	D3DPalette *palette = D3DDevice_CreatePalette2((D3DPALETTESIZE)g_43e8d8[index]);
	D3DPalette *result;
	bool created;
	if (palette == NULL)
	{
		result = NULL;
		created = false;
	}
	else
	{
		result = palette;
		created = true;
	}
	*out = result;
	return created;
}

extern "C" VOID WINAPI XGSetPaletteHeader(D3DPALETTESIZE, IDirect3DPalette8 *, UINT);

// @retail 0x15b70
void function_015b70(void)
{
	long stage;
	long group_index;
	s_palette_tag_data *field_4_7;

	for (stage = 0; stage < 4; stage++)
	{
		D3DDevice_SetPalette(stage, g_484dbc);
		g_484dc0[stage] = NONE;
	}

	long tag_index = g_4e0350->sources[g_4686c4].tag_index;
	g_467000 = NONE;
	g_5093ac = 0;
	if (tag_index != NONE)
	{
		field_4_7 = g_4e3b44[tag_index & 0xffff].palette;
		for (group_index = 0; group_index < field_4_7->group_count; group_index++)
		{
			s_palette_group *group = &field_4_7->groups[group_index];
			for (long i = 0; i < group->palette_count; i++)
			{
				if (g_5093ac >= 0 && g_5093ac < 32)
				{
					XGSetPaletteHeader(D3DPALETTE_256, &g_484dd0[g_5093ac], (group->palettes + i * 0x400) & 0x7fffffff);
					g_5093ac++;
				}
			}
		}
	}
}

// @retail 0x15c90
void function_015c90(long stage, long index)
{
	if (index != g_467000 && index >= 0 && index < g_5093ac && index != g_484dc0[stage])
	{
		D3DDevice_SetPalette(stage, &g_484dd0[index]);
		g_484dc0[stage] = index;
		g_467000 = index;
	}
}

// @retail 0x15cd0
dword function_015cd0(long index, dword entry)
{
	dword result = 0xff4060;

	if (index >= 0 && index < g_5093ac)
	{
		dword *palette = (dword *)(g_484dd0[index].Data | 0x80000000);
		if (palette)
		{
			result = palette[entry & 0xff];
		}
	}
	return result;
}

s_palette_storage g_palette_storage;

s_palette_cache_storage g_palette_cache_storage;
