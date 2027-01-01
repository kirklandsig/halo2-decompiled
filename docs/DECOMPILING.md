# Decompiling a function

This guide shows how to change a function and check that the original
compiler still produces the same machine code. It also covers writing
an unfinished function in a fork.

Here, *retail* means the original Xbox executable (XBE). Replace `<va>`
in commands with the hexadecimal address from the function's `@retail`
marker or the `va` column of `config/functions.csv`, for example `163ba0`.
Run the commands from the repository root. For the checks to run before a pull
request, see [Working](../CONTRIBUTING.md#working).

## Before you start

- **Provenance:** follow [PROVENANCE.md](../PROVENANCE.md). Nothing from
  leaked symbols, linker maps or internal builds (names, strings, comments or
  code) may be copied into the repository; name things by what they do.
- **Setup:** in a git worktree, set `RETAIL_XBE` to the retail XBE and
  `XDK_DIR` to the SDK's `xbox` folder if you use paths other than the
  [defaults](../README.md#build-and-check). Git leaves out
  `orig/` and `sdk/`. Follow [Start here](START_HERE.md#1-set-up-once).
- **Pick a function:** all game and physics library functions match, so choose
  one you want to improve. [Reading the source](READING_THE_SOURCE.md#where-to-start)
  shows how to find it. In a fork, to list up to 20 ready functions without source,
  smallest first, run
  `python tools/matching/ready.py` (or, for the physics library,
  `python tools/matching/ready.py --owner third:physics_library`; see [the
  physics library](#the-physics-library)). The tool treats mutually recursive
  functions as a group. Outside the group, each known callee with the same
  owner either matches or has source. A callee with source can still differ
  from retail.


## Steps

1. **Read the retail code** with `python tools/disasm.py <va>`. The first
   line gives the address, size, owner, optimization style, evidence for
   that style and name or `-`. The instructions follow.
   - `config/functions.csv` gives the function's size in bytes. Its `calls`
     column lists the targets of direct calls and tail jumps.
     Its `name` column holds only library functions' names, from their
     signatures in the SDK libraries; the `object` column is empty.
   - Note which arguments arrive in registers. With link-time code generation
     (LTCG), the compiler chooses calling conventions for internal functions.
     Start with normal C++ and compare the registers it chooses with retail's.
2. **Find related source.** It may be:
   - the function of the same name in the Halo CE decompilation
     (punpckhdq/halo). It was CC0 until commit `8bde956` (2026-10-17) and is
     AGPL-3.0 since. Its fork [bnunu/halo-1](https://github.com/bnunu/halo-1) also lists AGPL-3.0.
     The AGPL revisions may be read to understand a function, but copy nothing from them: no
     code, names or structure;
   - a neighboring matched function;
   - the structures in `include/`.
3. **Write the function** in the `src/` file it belongs to. Group functions by
   what you can see in the executable: neighboring addresses, shared data,
   and type or callback tables. Name the file for its work.
   - Put a new `.cpp` in its subject folder under `src/` and shared declarations in the
     matching header under `include/`. Filenames must be unique across both
     trees ignoring case. Use just the filename in quoted includes.
   - Link each source and header exactly once in the first cell of a table row
     in the folder's `README.md`. They may share a row. Link a new folder's
     page from the [source map](../src/README.md) or [physics library map](../src/physics_library/README.md).
     See the [source tree tests](../tests/test_source_tree.py).
   - The [build](../tools/build.py) appends unlisted sources in name order.
     When [splitting a file](C2_ORDER_RULES.md#4-which-file-a-function-may-stand-in),
     put new filenames beside the old one in `config/source_order.txt` without
     folders. Keep the same flags.
   - Keep the existing `@retail` marker. For a new definition, put
     `// @retail 0x<va>` on the line above it. If a stub already stands
     for that address, remove the stub. The checker rejects two markers
     for one address.
   - Use `PRIVATE` for functions intended only for this file. The macro in
     `include/base/base_definitions.h` expands to nothing, so the function still
     has external linkage.
4. **Check the file's flags.** Keep an existing file's flags. For a new
   file, put `// @flags <flags>` among the first 30 lines. Without that
   line the build uses the file's entry in `config/files.json` or the
   default there. For game sources the checker puts `/GL` and `/Gr` before the file's flags,
   so a later `/GL-` turns off LTCG.
   For `owner` `third:physics_library`, follow [the physics library](#the-physics-library).
   For a new game file, start with the `style` column of `config/functions.csv`:
   - `speed`: `// @flags /O2 /Gr`
   - `size`: `// @flags /O1 /Gr`
   - `unknown`: try `/O2` first. If it does not match and the `evidence`
     column contains `ebp` (a frame pointer), try `/O1`.
   If a callee gets inlined that retail calls, add `/Ob1` (`// @flags /O2 /Ob1 /Gr`).
5. **Callees.** Every call out of the function must reach the right function:
   - *Matched or in-progress game functions:* declare them (a header in
     `include/`) and call them; their `@retail` markers tie them to retail.
   - *External code* such as Bink and functions still missing in a fork:
     write a stub in `src/stubs/<owner>.cpp` with a plausible signature,
     with `// @stub 0x<va>` (retail's address) above its definition. The body
     does not matter; the signature and calling convention do. Stubs are
     compiled without `/GL`, so they keep the standard convention retail uses
     for code outside the project. A stub is not compared with retail and gets
     no stand-in.
   - *Library functions* (CRT, XAPI, D3D, ...): nothing to write. Declare
     them and call them; the SDK libraries are linked. `tools/libsig.py`
     identifies library functions by their byte signatures.
   - *Direct3D:* use the public D3D API even when the retail listing shows
     calls to internal functions. The build links `d3d8ltcg.lib`, and LTCG
     inlines parts of it into the caller as in retail. Never write a stub for
     a D3D internal. The members in `D3D_OBJECTS` in `tools/build.py` are linked as objects
     in retail's order, before the libraries:
     LTCG gives the push-buffer functions their calling conventions by the
     order in which it reaches them. The first build extracts them from your
     SDK into `build/d3d8ltcg/`.
6. **Check the edit** as in [Working](../CONTRIBUTING.md#working).
   If you use [the fast check](#the-fast-check), run the plain check first
   after a header edit or a branch switch. Trust the plain check if the two
   disagree. Look for `MATCH` beside each address.
   `DIFF` gives the offset of the first difference. The fast check records
   it in `build/report-fast.json`, the plain check in `build/report.json`.
   `MISSING` means the checker cannot find the function in the linked image.
   Things that usually decide a match:
   - **types:** `short` against `long`, signed against unsigned;
   - **the order of terms** in floating-point expressions;
   - **whether a value goes through a local variable,** and whether a
     parameter's address is taken (that keeps it on the stack);
   - **an argument or local that retail keeps on the stack:** take its address
     (`T const *x_reference = &x;`) so our build keeps it there too, and say
     why in a comment;
   - **the file's flags** (`/O1` against `/O2`, `/Ob1`);
   - **bit tests:**
     - Retail's `shr reg, N; test reg8, 1` before a branch comes from a
       one-bit value converted to `bool`: `TEST_FIELD_BIT` on a one-bit
       field (`include/base/base_definitions.h`), or `(bool)((x >> n) & 1)`.
     - A mask (`x & 0x1000`) or a bare `(x >> n) & 1` in a condition
       compiles to `test reg, mask` instead.
     - To find candidates, look for `shr reg, N` followed by `test reg8, 1`
       in a retail function whose source tests the same field with a mask.
7. **Stop after 20 tries,** or when only register choice or operand order
   differs. If the function matched before your edit, restore the match.
   For an unfinished function in a fork, leave its marker and run the plain
   check to record the first difference and the status
   [`near` or `todo`](#what-a-match-means).
   `python tools/matching/near.py` groups the `near` rows in
   `config/functions.csv` by source file, with counts and sizes. It needs
   no XBE. If a call passes arguments in the wrong registers, check the
   callee first. See
   [Calling conventions under LTCG](#calling-conventions-under-ltcg).
8. **Check the whole program.** Follow [Working](../CONTRIBUTING.md#working)
   to compare the full reports. Every previous match must still match.

## The fast check

The plain check builds and links the whole program even when you give it
one address. The fast check uses a smaller program, called the reduced
image, for just the functions you ask it to check:

    python tools/check.py --fast <va> [<va> ...]

You can also give `@file` with one address per line. The fast check builds or reuses
one image for all the addresses. It follows retail's calls through marked
functions and includes their source files. It stops at stubs.

The last full build helps it find three more things:

- sources that define functions and globals named in the selected bodies,
  their direct callees and their local helpers;
- sources that take the address of a selected function or a direct callee,
  and stubs that call either;
- objects from libraries compiled without LTCG.

It prints the same kinds of results and instruction listings as the plain
check, then the time spent preparing, compiling, linking and comparing.

- The fast check writes its results to `build/report-fast.json`. It leaves
  `config/functions.csv` and `build/report.json` alone. Each fast check
  replaces the previous fast report.
- Without a full build in `build/`, the fast check warns you and skips the
  three lookups above. Any plain check supplies a full build. Run one after
  switching branches or editing a header so the fast check uses the current
  program's symbols and calls.
- If the calls lead to hundreds of source files, the reduced link can take
  as long as a full link. Check functions from the same file or area together
  so they share one link.

A `CAVEAT` line warns that the reduced image may build a function
differently from the full one:

- *builds differently here than in the last full build*: the function or a
  direct callee differs from the last full build even though the objects
  appear unchanged. Code outside the reduced image can account for it
  (such as a callee that takes a `float` in `xmm4` only in the full image).
  Trust only the plain check for this function.
- *calls or global references reach what the reduced image leaves out*: a
  function the full build may inline, or a global defined in a source the
  image leaves out. Run the plain check to settle the result.
- *not in the last full build*: the checker could not identify the function
  there, so it cannot tell which sources took its address. Run a plain
  check to bring the full build up to date.

For the first caveat, the checker compares a function only if its object
file and those of its direct callees predate the last full executable.
It tests each direct callee the same way. It skips library functions
and assumes library objects are unchanged. After an edit, the absence of
this warning does not tell you that the two builds agree.

### The score

For an instruction listing, add the number of `!!` lines
to the absolute difference in length in bytes. If the bytes match but
address targets differ, the score is the number of differing fields.
A match scores 0. A missing function has no score.

`python tools/check.py --scores` prints the unmatched entries in
`build/report.json` as CSV. A plain check with addresses updates only
those entries, so the report can contain results from several runs.
The score shows progress without deciding the status. A function that
goes from 40 differing instructions to 3 is still `todo`.

In a fork with unfinished functions, keep the lowest-scoring version that
preserves the function's meaning and all existing matches. Use the plain
checker's score in the [near miss note](#near-misses).
Commit each improvement so a lower score is never lost.

## Calling conventions under LTCG

- **Check the callee first.** LTCG uses an internal function's body to
  decide which arguments go in registers and which stay on the stack.
  If the body differs from retail's, the calling convention can differ too.
  Even a caller with the right source can then pass arguments in the wrong
  registers. Contributors and the maintainer often match several callers
  by fixing one callee.
- **Read retail's evidence.** `ret N` at the end of a function says how many
  bytes of arguments it takes from the stack. What each caller loads into
  `eax`, `ecx`, `edx`, `ebx`, `esi` or `edi` just before the call says which
  arguments travel in registers. Compare both with ours.
- **When an argument stays on the stack.** As far as we have seen, LTCG
  leaves an argument on the stack when the callee takes its address, uses it
  only once as a memory operand, or keeps it in `ebp` or a callee-saved
  register and also uses it elsewhere. To move an argument between a register
  and the stack, change how the body uses it, not how it is declared.
- **Idioms that have worked:**
  - reordering a function's parameters, with every call site changed to match;
  - removing a `volatile` that keeps parameters on the stack where retail has
    them in registers;
  - reading a parameter at its later use as `*(T const volatile *)&parameter`,
    or a field as `*(long volatile *)&pointer->field`.

  Try a plain-source fix first. A `volatile` access is acceptable only on a
  parameter, a local or data reached through a pointer, never on a global
  (see [What not to do](#what-not-to-do)), and it needs a comment saying why.
  These idioms change how a value travels, never which value; see the
  permuter's [false matches](#false-matches).
- **Aligned locals can block `ebx` arguments.** A local declared
  `__declspec(align(N))`, an `__m128` local or an `_mm_*` store can make the
  compiler align the frame (`ebp` keeps the old `esp`, then `and esp, -N`).
  Under LTCG such a function stops taking arguments in `ebx`, even where the
  realignment is optimized away. If retail's prologue aligns the same way,
  keep it. If it doesn't, write the stores as plain `float` stores, or through
  a helper that takes a pointer, and the register arguments come back.
  Before inlining, the compiler marks the function that declares the aligned
  local. Its direct callees also lose their `ebx` arguments. The effect
  travels through each `/Ob1` callee to its own callees and stops at an
  `/Ob2` callee. For example, changing `0x279410` can affect `0x182b90`
  through `0x1cfd10`. Where
  retail's frame is aligned and its callees still take `ebx` arguments, move
  the aligned locals into an inline helper: the helper's locals join the frame
  only after inlining and the caller's code stays the same. The helper is then
  the marked function, and a function the helper itself calls still loses its
  `ebx` arguments, so keep the calls that need `ebx` out of the helper
  (`src/physics/physlib_contact_impact.cpp`).
- **Link order.** `config/source_order.txt` gives the link order of the game sources.
  Unlisted files follow in name order. Compilation can run in parallel.
  A file's folder plays no part in it. The code LTCG generates for some
  functions depends on that order. When you rename a file, change its line there
  and leave the line where it is, then run the full check. [Which file a function may stand in](C2_ORDER_RULES.md#4-which-file-a-function-may-stand-in)
  has the rules for cutting files and moving functions.

### When the signature and the call disagree

Compare these two uses of an unused parameter.

- [The box edge helper](../src/base/math/box3f_points_and_edges.cpp) always writes twelve pairs.
  The source keeps the capacity parameter of `box3f_get_edges`. LTCG drops
  it and the callee pops eight bytes. A stack listing alone misses the
  parameter.
- [The screen vertex callback](../src/rendering/quad_vertex_copy.cpp) ignores its middle argument
  too. But [the draw](../src/rendering/render_device.cpp) passes the address of
  `screen_quad_fill_vertices` to `push_buffer_draw_vertices`. The callback
  keeps three stack arguments. Compiling it without that caller lets LTCG
  remove the unused argument and pass the others in registers. Check how
  the program uses the address before adding a `standard` marker.

A change in a different file can also move arguments. Including
[`antenna_chain_create`](../src/effects/flexible_chain.cpp) in the link changes the registers assigned
to [the cache slot comparison](../src/maps/cache_file_slots.cpp). The definition
of `cache_file_slot_is_worse_than` and its caller agree on current best
first, candidate second. Check the full link even when the two files
share no calls.

### Calls, storage and rounding

- [Animation placement](../src/ai/movement/path_transitions.cpp) keeps the local,
  inverse and source matrices together. With separate buffers LTCG can
  merge the inputs around the assembly body of `matrix4x3_concatenate`
  and remove the inverse calculation. Check the input addresses as well
  as the call instruction.
- A call can leave a scratch register live when LTCG sees that the
  callee preserves it. The sprint rest scale (`rest_scale`) in
  [`player_perform_action_requests`](../src/players/player_lifecycle.cpp) stays in
  `xmm2` across several calls in the retail listing.
- A store through a pointer can make a global lookup necessary again.
  In [player actions](../src/players/player_lifecycle.cpp), the secondary pickup
  sets `flags_word` and passes the same player pointer to
  `player_clear_weapon_view`. Looking up the player again after that store
  can introduce another load if the compiler cannot rule out aliasing.
- [Quad alpha](notes/screen_quads.md) uses a single precision reciprocal.
  [`pack_alpha`](../src/base/math/color_packing.cpp) multiplies by 255 on the x87
  stack and converts with `fistp`. Rounding the product to a float before
  conversion can change the integer at a rounding boundary.
- The linker can give two functions one address. The always true
  `looping_sound_tracking_data_equal` in [looping sounds](../src/sound/looping_sounds.cpp)
  and `c_object_type_definition::can_create_for_view` in
  [object simulation](../src/network/simulation/simulation_object_entities.cpp) share the same
  body in the link map. Check the map before assigning another retail marker.

## Stand-ins: marking functions

For each `@retail` marker except `vcall` and `adjustor`, the build generates
a caller to keep a separate copy of the function in the linked program.
This caller is the stand-in. The build compiles `build/gen/<stem>_tu.cpp`,
where `<stem>` is the source file's name without `.cpp`. It contains an
`#include` of the source, then
`#pragma auto_inline(off)`, `#pragma inline_depth(0)` and the stand-ins. They
share the source's translation unit, so:

- types defined inside the `.cpp` are fine as parameters;
- explicit `__stdcall` / `__cdecl` / `__fastcall` declarations are fine (the
  stand-in uses the declaration already in scope; taking the function's
  address is fine too);
- member functions, constructors and destructors (`T::m`, `T::T`, `T::~T`) can
  be marked. The stand-in calls them on, or constructs into, a volatile buffer.
  Methods are called by qualified name (`p->T::m()`), so a virtual method is
  called directly.
- **Virtual methods:** declare them `virtual`, as Bungie did, with the class
  deriving from its interface.
  - A marked constructor's stand-in makes the compiler emit the vtable.
    For a concrete polymorphic class with marked members but no marked constructor in
    this file, a separate stand-in copy-constructs the class before the
    inlining pragmas. The vtable exposes the virtual functions' addresses,
    so LTCG keeps their standard `thiscall` convention.
  - Every virtual function in such a class must have a body. Slots that are not decompiled yet may have empty inline bodies in the interface.
  - Never take addresses through globals to imitate a vtable.
- **Deleting destructors:** a vtable's destructor slot holds the compiler's deleting destructor. It calls the destructor, then `operator delete` when `flags & 1`. Don't write it by hand. Mark it instead:
  - with `// @retail 0x<va> deleting` above the class's destructor;
  - or, when the destructor is implicit, with a standalone `// @retail 0x<va> deleting <class>` line.

  The checker compares it with the compiler's `??_G`/`??_E`.
- **Implicit destructors:** when retail keeps a class's implicit (non-deleting) destructor out of line, mark it with a standalone `// @retail 0x<va> destructor <class>` line. The marker only names the compiler-generated `<class>::~<class>`; the checker compares its bytes like any other function.
- **Pointers to virtual member functions:** taking `&T::method` of a virtual
  method makes the compiler emit a short function called a thunk. It jumps
  through the method's vtable slot (`mov eax, [ecx] ; jmp [eax + 0x5c]`).
  In the source that takes the pointer, mark the thunk on a line of its own.
  Give the byte offset in hex with the `0x` prefix, as in
  [postgame_statistics.cpp](../src/menus_and_screens/postgame_statistics.cpp):
  `// @retail 0x234c5f vcall 0x5c`.
  The checker looks for the compiler's thunk for that offset (`??_9`).
  If nothing takes the pointer, expect `MISSING`.
- **Adjustor thunks:** a call through a base class can require a short
  compiler-generated function that adjusts `this` before entering the method.
  Mark it with `// @retail 0x<va> adjustor <class>::<method> <offset>`.
  For a deleting destructor, give just the class and offset, as in
  `// @retail 0x31bab0 adjustor c_physlib_constraint 8`. The vtable supplies
  the thunk. It gets no stand-in.
- **Functions called from library code:** callers compiled without LTCG
  can require a game function to keep its standard convention. The build
  looks for callers in `config/functions.csv` whose owner is neither `game`
  nor `eh` and whose `source` is empty. For a marked game function or method
  they call, it stores the address in a generated global. Callers with source,
  including decompiled physics library functions, do not trigger this rule.
- **Standard convention with no visible reason (last resort):** a few retail functions keep the standard stack convention (`__stdcall`, `ret N`) although nothing in retail's image holds their address and every caller is LTCG code. Under LTCG such a function gets a register convention unless its address escapes. For these, and only these, mark the function with `// @retail 0x<va> standard`. The build then gives it the same generated address global as a function called from library code. That global is data, so the checker never compares it.
  - **When it is allowed:** only after the body matches retail byte for byte with the standard convention, and the ordinary idioms have failed. Write the function `__stdcall` (or as the method it is) as Bungie would have. Never use the marker to steer a function whose retail convention is a register one, and never on stubs or destructors; the build rejects those.
  - **Before the body matches (frame alignment):** the marker may go on an unmatched function when retail's own bytes show the case: its prologue self-aligns its frame (`and esp, -8`), which our build does for such a function only when its address escapes, and it takes no arguments, or retail's callers push every argument as the standard convention does. Its evidence comment says the body doesn't match yet and names the callers the marker lets match.
  - **Constructors:** C++ cannot take a constructor's address, so for a constructor marked `standard` the build instead compiles a caller without LTCG (as it compiles the stubs): `build/gen/<stem>_standard.cpp`, made of the source's `#include` lines and one function per `standard` constructor to construct the class in a volatile buffer, linked as `standard_<stem>.obj` after the stubs. A function that code outside LTCG calls keeps the standard (`thiscall`) convention. The class must be declared in a header the source includes; the constructor's body stays in the source's own LTCG object. Check its callers too. The evidence rules below apply as for any function. `0x2c4ea0` in `src/menus_and_screens/profile_and_variant_screens.cpp` shows the marker on a constructor: in retail it lies on a call cycle and LTCG keeps the default convention for a cycle member it reaches through a back edge.
  - **Abstract classes:** placement new cannot construct an abstract class.
    Use `abstract` instead of `standard` for its constructor, as in
    `// @retail 0x31bbd0 abstract` in
    `src/physics_library/constraints/physlib_rigid_constraint.cpp`. The stand-in calls
    the constructor explicitly on the buffer (`p->c::c(...)`, which MSVC accepts).
    Derived classes call it as usual.
  - **Evidence for `standard`:** put a comment above the function that records three things:
    1. Retail's body matches only with the standard convention: the build with the marker matches, and without it LTCG moves the arguments into registers.
    2. Retail holds no reference to the function's address: no data or code in retail holds it, and its callers (list them) are all LTCG code that pushes every argument.
    3. Which idioms were tried and what each gave, for example taking a parameter's address (which keeps the arguments on the stack but changes the body) or `/GL-`.

  [The sound cache request](../src/sound/sound_cache.cpp) at `0x218850`
  shows the marker and the `__stdcall` declaration.
- **Function pointers in data:** a table or struct of function pointers belongs in the source only when retail's data holds those addresses. Write it as that data, named by its retail address. Never use a global, or a dummy parameter, only to steer a calling convention; the `standard` marker above is the only way to do that, and the build, not the source, holds the address.

Stand-ins read arguments from a volatile buffer. For a class or struct
passed by value, they use a plain pointer because the usual copy constructor
cannot take a volatile argument.

## The Bungie-code boundary

The last game function starts at `0x2cb4e2`. The first library function
starts at `0x2cb510`. Its definition here is
[`zlib_pack_buffer`](../src/base/zlib_deflate_block.cpp). Its bytes differ
from retail's, which is why the full check exits 1 even when every game
and physics library function matches. From `0x2cb510` on, `.text` holds
libraries and third-party
code (zlib, XAPI, the physics library, CRT, Rockall, voice, WMA, Bink, DSOUND,
compiler stubs). `config/owners.json` records this: `tools/inventory.py` applies
it last, so `game` rows in `.text` at or above `game_end` become `other:library`,
and each entry of `ranges` (`{"start", "end", "owner", "note"}`) sets its rows'
owner outright. The checker's game totals count only `game` rows.

## The physics library

The physics library linked into the game is decompiled too: its rows in
`config/functions.csv` have the `owner` `third:physics_library`, and all of them match.
`python tools/check.py` counts them on their own line. Check the `owner`
column before applying the rules below. Even in `src/physics_library/`,
a `physlib_` file can contain game code. The library was compiled without
LTCG, so its calling conventions don't depend on the rest of the program.

- **Flags:** start new files of the physics library with `// @flags /O2 /GL-`. Keep the flags of
  existing files. Some also use `/Ob1` or `/GX`, and
  `src/physics_library/compound_contacts/physlib_tree_overlap.cpp` uses `/Od`.
  Leave `/arch:SSE` off new library files. The library's `__m128` code
  needs no such flag, and its scalar code uses x87.
- **Conventions:** standard ones. Member functions are `thiscall`. Write free
  functions `__cdecl` explicitly, because the build adds `/Gr` to every file.
  A member function can return even a one-byte record through a hidden pointer
  (`ret 4` when that is the only stack argument).
- **Code shape:**
  - Vector code uses SSE intrinsics (`__m128`, `_mm_*`); functions with
    `__m128` locals realign their frame (`and esp, -16`), as retail does.
  - Scalars use plain `float`.
  - Every function is 16-byte aligned, with `int3` fill.
- **Files:** group neighboring functions in a file named `physlib_` and what
  they do. For new files and splits, follow [step 3](#steps).
- **Calls:** the physics library calls back into the game through ordinary
  `cdecl` calls and through a game-provided object's vtable. The game
  functions that the library calls never change its convention.
- **Provenance:** name the library's code only by what it does, as with the
  game's. Never use headers, documentation, samples or source from the
  library's SDK, even versions that were once free to download (see
  [CONTRIBUTING.md](../CONTRIBUTING.md#contribution-provenance)).

## The whole-program inlining threshold

The compiler lowers its inlining limit as the program grows. Adding code
in one file can make the compiler stop expanding calls in another.
[The inlining limit](INLINE_LIMIT.md#2-the-limit) explains how the compiler
uses the size of the whole program.

`tools/build.py` keeps the result stable as code is added:
- It generates `build/gen/ltcg_ballast.cpp` and links the resulting
  `build/obj/ltcg_ballast.obj`. Its 9,000 small functions keep the program
  above the size threshold. The linker drops them because nothing calls them.
- The build compiles the ballast with `/d2inlT81` (`INLINE_THRESHOLD`).
  This sets the starting limit for the whole link. At this program size
  the compiler subtracts 10, giving a limit of 71.

Don't change `INLINE_THRESHOLD` or the ballast without a full
`python tools/check.py` run. For a single function that inlines differently
from retail, try an `inline` helper or `/Ob1`.

## Near functions: the permuter

When a function differs from retail by a few instructions and the obvious
rewrites have not helped, let `tools/matching/permute.py` search for you:

    python tools/matching/permute.py <va> [--tries N] [--seed S] [--time-limit SECONDS] [--write]

The permuter finds a function marked `// @retail 0x<va>` or
`// @retail 0x<va> standard` and tries changes to its body:

- swap operands, reorder statements or declarations, or change local integer types;
- introduce temporaries or hold a repeated literal or constant in one local;
- rearrange `if`/`else` branches, exchange `for` and `while`, or rewrite
  `+=`, `++` and `a = b = 0`;
- name an `&&` condition with a `bool`, exchange `||` and `&&` conditions
  for `else if` and nested `if`, or exchange `?:` for `if`/`else`;
- swap or rotate call arguments, or try `volatile` reads, stores and pointers.

It tries argument rearrangements most often. Read [False matches](#false-matches)
below before keeping one.

The permuter rebuilds each variant in a scratch copy and keeps the lowest
score. Its score differs from the [checker's](#the-score). It counts
differing instructions and adds one point per four whole
bytes of length difference. A difference with no `!!` lines scores 1.
A score of 0 still needs confirmation with `python tools/check.py <va>`,
which also checks the targets of absolute address fields.

The default is 200 tries. With `--fast` and `--time-limit`, the search
uses the time available unless you also give `--tries`.
`--seed` controls the random choices. A time limit or the order in which
workers finish can change the result. The permuter prints the best score
and tries per second. It prints a unified diff when the score improves.
With `--write` a strictly better variant is written back to the source file.
Read the diff before you keep it: a changed local type, a swapped argument or
a `volatile` access can change what the function means, and a variant that
matches by accident still has to read like Bungie's code.

For near misses, the fast search is usually the better choice:

    python tools/matching/permute.py <va> --fast --anneal --jobs 4 --time-limit 600 --write-only-match

- `--fast` scores each variant on a reduced image (the function, its callees
  and what it needs), which takes seconds instead of a full build. Every
  improvement is confirmed by a full build. If the reduced image scores the
  original differently from the full image, the search stops at once and says
  to run it without `--fast`, because it would optimize the wrong score.
- `--jobs N` scores variants in N workers, each with its own scratch folder
  and copy of the build cache. With current objects, each can reuse most of them
  on the first build. Run a plain check after editing headers so the
  copied objects reflect those edits.
- `--depth N` limits how many levels of callees the reduced image follows
  (default: all).
- `--context <va>` adds another function's units to every reduced image
  (repeatable). Some functions only build as retail beside their callers or
  siblings; without the extra units the reduced image scores them differently
  and the search refuses to start.
- `--allow-mismatch` searches the reduced score even when it disagrees with
  the full image, for a draft too far from retail for a plain full search.
  Every improvement is still confirmed by a full build, but the two scores may
  not move together, so read the confirmation line before keeping a variant.
- `--anneal` lets the search accept some worse variants and restart, so it
  can get past a local minimum, and enables the type-aware mutations
  (`TYPED_MUTATIONS` in `tools/matching/permute/typed_mutations.py`).
- `--batch K` works for free functions and methods that can run in a derived class.
  A copied method cannot access the base class's private members. Leave it off for
  constructors and destructors. It builds up to K variants at a time as renamed copies
  of the function in one compile of its source and one link with the reduced
  image's other objects, and keys each copy by its compiled code. By default,
  most repeats reuse the earlier score. New code, audited repeats and copies
  without a key get individual builds.
  Try `--batch 32` or `--batch 64`. `--audit` takes a fraction from 0 to 1
  (default `0.05`). Each repeat has that chance of being scored again.
  The search reports a hidden change if the scores differ.
- `--check-mutations` tries each mutation and compiles the single-mutation
  variants it finds in batches (without searching). It prints how many fail to
  compile. Pass `--batch K` (default 64) to set the batch size.
- `--write-only-match` writes an improvement only if its full-image permuter
  score is 0 and `config/functions.csv` lists every other marked function
  it calls as `matched`. It ignores self-calls and stubs. It reads the
  callees' recorded statuses without rechecking them. Confirm the result
  with the plain checker.
- `HALO2_TOOL_TIMEOUT` (seconds, default 600) limits each compiler or linker
  attempt. On timeout under Wine the build tries to kill the process group.
  It retries once if it can confirm the tool stopped.

### False matches

Under LTCG a function that doesn't match yet takes its
argument registers from its own body. So swapping the arguments at a call to
such a function can reproduce retail's bytes while passing the wrong values,
and the checker counts it as a gain. Never keep an argument swap at a call to
a function that doesn't match, unless you change that function's parameters at
its definition and every call site the same way.

### An outside tool: the h2m workbench

[h2m](https://github.com/andrewnakas/h2m-workbench), by andrewnakas (GPL-3.0), is
a command-line workbench for the last part of a match. It scores whole-file
variants of a source file against retail without touching your tree, explains
the difference that is left (difference classes, a register map, the
instructions only retail or only ours has), keeps a ledger of every variant it
has scored, finds matched functions that show a given retail pattern, and can
search source rewrites on its own. Game (LTCG) functions are scored through a
reduced image in a private scratch root. Its README covers the setup
(`H2M_ROOT` points at your checkout). What it finds faces the same rules as the
permuter's output: read the diff, and keep a form only if it reads like
Bungie's code.

### Measured dead ends

@andrewnakas measured these over the open game functions from 2026-12-04 to
2026-12-06 and wrote them up in
[#9](https://github.com/kirklandsig/halo2-decompiled/issues/9#issuecomment-7468784798).
They can save a long search:

- **Register choice.** In the functions tested, `__assume(cond)`,
  `t = v + k; t - k`, taking a value's address, `__noop` and inline
  wrappers that just return their argument did not change which registers
  the compiler chose. This held with and without LTCG.
- **Search limits.** Permuter and beam searches over accepted source forms,
  template and note miners, control-flow restructuring, and frame-packing or
  flag models found no match when the remaining differences were
  register-coloring order, instruction-scheduler ties and stack-slot order.
- **Changes outside the function finish only a body that is already right.**
  When only a few instructions differ, check the callee's parameter order,
  `inline` or `/GL-`, a move to an `/Ob0` file, and the layout of shared data.
  Use retail's calls to decide which callee to investigate, and do not move
  flags without evidence in retail. Trying callee edits on an unfinished body
  usually loses existing matches; check the whole program before keeping a
  change.

## What a match means

The checker compares the function's bytes. Where the linker relocates an
address, the checker compares what it points to. Jumps within a function
and jump table entries must reach the same offsets in both builds.

- **Calls and jumps to other functions.** An `@retail` or `@stub` marker
  ties our function to a retail address. The targets must agree in both
  directions. The compiler's own copy of a helper can also match the marked
  version, as with `??_H` and `vector_constructor_iterator`. For unmarked
  targets, the checker compares the map symbol with the inventory's `name`
  when both are known. It recognizes library aliases.
- **Calls into the libraries.** The game was linked with libraries that are
  not part of this repository, and the inventory names few of their
  functions. So `tools/library_code.py` compares code: the library function
  that our build holds at the call's target must be the code at retail's
  target. Fields that the linker fills in are masked. The comparison follows
  calls and checks references to constants and variables, which tells apart
  the many functions that only hand their
  arguments on or set one variable. It also finds where the libraries keep
  their variables. An offset past the last one that a library's own code uses
  can belong to data that the linker map leaves out, so it proves nothing.
  A target that differs demotes the match, as for a wrong target inside the
  game. A listed version stays unverified. So does a target with no known
  difference and fewer than six bytes of evidence from code and constants,
  including callees. A verified library function can stand for only one retail
  address unless several symbols share its linked address.
- **Other versions of library functions.** Some differences come from another version of a library.
  Others come from which copy the linker kept or which function the optimizer called.
  `config/library_versions.csv` lists them by address, with the reason. A row
  has a name if the game itself calls the function. A row without one stands
  for a function inside a library, and counts only where a library function
  calls it. The graphics library is an exception: the optimizer builds it
  together with the game and can put its code into the game's functions, which
  then call the inside of the library directly. A row can also name a variable
  of the source that stands in for a library's, because not every version of
  the library has it. Add a row only after comparing the two functions or
  variables, because a wrong one looks just the same.

- **Absolute addresses.** The checker knows the retail addresses of marked
  functions and of globals listed in `config/globals.csv` or named
  `g_<address>`. It compares offsets from those addresses. For strings and
  floating-point constants, it compares the bytes at the targets.
- **Unknown sizes.** The linker map gives no sizes. If a nonzero offset
  into a global of unknown size differs from retail's, the checker looks
  for another verified reference that reaches
  at least that far into the global in this run. Without one, the field
  stays unverified unless it conflicts with a library variable.
  Unverified fields do not count against a match.

The `targets` entry in `build/report.json` counts verified, differing and
unverified fields that leave the function. The summary covers functions
whose bytes match before the final target checks.

For a difference in the instruction listing, `near` requires equal lengths,
complete disassembly and at most two differing lines. Otherwise the status
is `todo`. If the bytes match but the final target check finds differences,
one or two differing fields give `near` and more give `todo`. In that case
`DIFF` lists our target and retail's for the first eight differing fields.

After a full check, `python tools/d3d_call_audit.py` screens matched game
functions for direct calls to unexpected D3D8 library targets. It compares
retail callee bodies with uniquely matching linked bodies after masking
relocations and lists how many other matching source files agree. Inspect
the call sites before using a result; this diagnostic does not assign names
or change the checker report.

## Naming and readability

Changes to names, types and file layout must keep every match.
See [Working](../CONTRIBUTING.md#working) for the checks.

- **Where names come from:** only the code itself, the retail executable's own
  strings and constants, and SDK constants such as `XC_LANGUAGE_*`. See
  [PROVENANCE.md](../PROVENANCE.md) for the sources a name must never come
  from. Keep `function_<address>` for anything whose purpose the code doesn't
  show.
- **Functions:** `subsystem_object_verb` in lower snake case, with one prefix
  per subsystem: `saved_game_storage_update` acts on the whole store,
  `saved_game_type_get_storage_name` on one file type.
- **Types:** `s_name` for structs, `c_name` for classes, `e_name` for enums with
  `_name_value` members, `k_name` for constants and counts. Grep `src/` and
  `include/` for a name before adding it to a shared header.
- **Globals:** `g_name`, with a row in `config/globals.csv` that has its
  address and says what it holds. One whose purpose the code does not tell
  is `g_<address>` and needs no row. After a full check, run
  `python tools/address_fields.py --found`. It prints candidate rows for
  globals with unique names and no known address, outside library objects.
  References in functions whose bytes match must agree before the final target checks.
  It leaves `config/globals.csv` alone.
- **Data layouts:** put a subsystem's structs in a header named after it.
  Check every struct's size, and any offset you are unsure of, with
  `CHECK_SIZE(s_foo, 0x40);` and `CHECK_OFFSET(s_foo, bar, 0x1c);` from
  `include/base/layout_checks.h`. This compiler has no `static_assert`.
  For an array member, give `CHECK_OFFSET` the array's name without a
  subscript. Use `unknownNN` only for a member that nothing reads, with
  `NN` its hexadecimal offset.
- **Declarations:** what other files use is declared once, in the header of
  the file that defines it (`foo.cpp` has `foo.h` in the same folder under
  `include/`), with its
  calling convention written out. Include that header where you use it. A
  header brings the types it needs (`<stddef.h>` for `wchar_t`: this compiler
  has none of its own) and names a type that it only passes on.
- **Files.** See [steps 3 and 4](#steps) for new files, splits, folder tables
  and flags. Move a function with its `@retail` marker to a file with the same flags.
- **Renames:** change the definition, every declaration and every call site,
  and nothing else on those lines. Leave `@retail` markers exactly as written.
  For a function, add one line to [RENAMES.tsv](RENAMES.tsv). Write `identifier`,
  the old name and the new name, separated by tabs.
  [The port](../port/compat/same_code.py) reads it to compare code across renames.
- **Function comments.** Above `@retail`, describe the function's purpose in
  the terms the code supports. Leave out guesses and [material from prohibited sources](../CONTRIBUTING.md#contribution-provenance).
  Keep required [evidence for `standard`](#stand-ins-marking-functions) and [near miss notes](#near-misses).

### Near misses

When you leave a function unmatched, keep a `// score N (was M):` note above
its marker. It says what still differs and what you tried, as short forms with
their scores, for example "a pointer local 87; the declarations swapped 91; a
600 s permuter run, none below 84". Add to the list rather than replacing it.
Read the note before starting on a function, and don't repeat a listed form
without a new reason.

## What not to do

- Do not add `__declspec(noinline)` or other attributes Bungie's code would
  not have had. Stand-ins keep functions out of line.
- Do not add `#pragma` lines inside a function body, for example an
  `inline_depth` pair around one call; they can change how the rest of the
  file compiles. A file-scope `#pragma inline_depth` around a whole function
  is fine.
- Do not steer code generation through globals. That means: no taking a
  global's address, or reading it through a `volatile` cast, as a trick (it
  stops the compiler hoisting loads of that global in every function that
  uses it); no reaching neighboring globals by offsetting one global's
  address; and no `volatile` function pointers as anchors. Write a global as
  the data retail holds.
- Do not keep an argument swap at a call to a function that doesn't match yet
  (see [false matches](#false-matches)).
- Do not commit anything from `orig/`, `sdk/` or `build/`.
