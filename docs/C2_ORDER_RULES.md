# Operand order, register ties and frame slots under c2 (VC 7.1)

If a source edit changes the machine code, these rules can help you find out why.
For moves between files, start with [section 4](#4-which-file-a-function-may-stand-in).

We traced c2, the part of VC 7.1 that generates machine code, on small programs compiled
one file at a time (`/GL-`) and on a reduced build of the game with link-time code
generation (LTCG). These rules describe what we observed. Counter-examples are welcome.

## 1. Commutative operand order (float add and multiply)

For a floating-point add or multiply, c2 puts the operand with the higher rank first.
Equal ranks keep their original order. The order of the operands can differ from the
order in which c2 computes them.

**Ids follow the order of first appearance.** c2 assigns a symbol its id when it first encounters the symbol
in the function's intermediate language (IL). A declaration alone does not give it an id.

- In `a + b`, c2 visits `a` first.
- In `x += y`, c2 visits `y` first.
- A member first named inside an inlined helper gets a late id.
- An early initializer gives the variable an early id if the function later reads the initial value.
  In [`projectile_trigger_explosion`](../src/weapons/projectiles.cpp) at `0xfc330`,
  `real inverse_count = 1.0f;` comes before the declaration of `center`. After the loop,
  `inverse_count /= (real)definition->maximum_attached_count;` gives the scale factor.
  In `center.x *= inverse_count` and the other two multiplies, `inverse_count` ranks
  below the field of `center`, so c2 loads the field first, as in retail.

**Variable ids come in groups of 32.** The first group supplies 31 ids, `1` through `0x1f`.
The 32nd symbol gets `0x100`. The following group starts at `0x1e0`.

**A float load's rank** is `0x10000 | (8 + ((h << 8) & 0xffff))`. The symbol that holds the load address
determines `h`. In the table, `low16` means the low 16 bits of the rank. A CSE temp is a temporary that
c2 uses to hold an expression for reuse during common subexpression elimination.

| Load | Address symbol | Resulting "class" (`low16 >> 13`) |
|---|---|---|
| `p->first_field` (offset 0) through a named pointer or parameter | the pointer itself, `h = id * 0x20` | `id & 7` |
| any field at a non-zero offset | a CSE temp for `p + off`, `h = id << 6` | `2 * (temp id & 3)`, even classes only |

So the class is a few bits of the address symbol's id. It is not a property of the load or of where the field is
written.

**Temp ids** are the positions of expressions in c2's table of values.

- They move in steps of 0x20 as IL size changes elsewhere, which leaves the class unchanged.
- They move by 1 to 3 when the number of distinct expressions created before them changes.
- The earlier c2 encounters a shared address expression, the lower its temporary's id.
  Naming the pointer at the top of the block lets later field loads use the pointer's own id
  or the id of an address temporary created early in the block.

**Products and sums of products.** In a product, the higher-ranked operand is loaded first:
`movss xmm, [hi]; mulss xmm, [lo]`. In a sum of two products, the lower-ranked product is computed first. A product's
rank is `(max + 2*min + 0x30) & 0xffff`, where `max` and `min` are the higher and lower operand ranks.
The result wraps at 16 bits.

**What this means for source work.**

- Moving an initializer, writing individual components differently, changing `a = a + b` to `a += b`,
  or naming a pointer can change the order in which c2 encounters symbols. This can change operand order
  in the generated code even when the calculation stays the same.
- Under [the review rules](MATCHING_WITH_LANES.md#real-source-or-a-score-steer), a change whose only
  purpose is to shift a temporary's id (such as a one-use local) is kept only with a byte match;
  unused locals, dead stores and other banned forms are never kept.
- When a shared inline helper first refers to several members, the helper determines their order of first
  appearance. Changing that order in the helper can affect any caller that inlines it. See the calls to `dot3f` in
  `actor_find_open_direction` in [actor aim](../src/ai/actor_aim_and_gaze.cpp) and to `cross3f_staged` in
  `light_shape_build_projections` in [lights](../src/rendering/dynamic_lights.cpp).

## 2. Register coloring ties

When two values have equal priority for register allocation, c2 uses a number called the tie stamp
to decide which value gets a register first.

- c2 scans the block backwards. Each value's stamp depends on its **earliest definition in the block**.
  The value defined earlier gets the higher stamp and is considered first.
- Symbol ids, first mentions and declaration order do not decide the tie.
  In a test with `/arch:SSE`, two local floats had the same number of uses.
  Swapping their declarations or their order at the first use left the stamps
  unchanged. Swapping the assignments that gave them their values swapped the stamps.
- Symbol ids do not break ties between integers either.

## 3. Frame slots

A slot is space in the function's stack frame. Several objects can use the same
slot if none needs its value while another writes there.

- Count each reference to a stack object as an operand in the intermediate language
  once, even inside a loop.
- **Packing order:** c2 packs smaller objects first. Among objects of the same size, it packs those with
  more references first. If the counts also tie, the object that reached the final count first goes first.
- **Slot choice:** an object joins the most recently created slot it does not interfere with; otherwise it opens a new
  slot.
- **Interference is recorded at definition points, on one side only.** X's list holds the objects that are live at
  one of X's own stores. A slot refuses X if X's list holds a member of the slot, *or* a member's list holds X.
- **Layout:** frames of `0x80` bytes or less keep slot creation order. For larger frames,
  c2 works out `references * 1000 / size_in_bytes` for each object and adds the results
  for all objects in a slot. The slots with the highest totals go lowest in the frame.
  Slots with equal totals need not keep their original order.

To change which objects share a slot, change their packing order or their interference. An extra reference
can change the packing order, as can reaching a tied count earlier. A store while the other object is live
prevents the two from sharing a slot. Another option is to use one variable for both jobs.

## 4. Which file a function may stand in

Most functions can move without changing their machine code. Check the compiler
flags and link order first. A move can change the code of callers too.

- **When splitting a file**, put the new file names beside the old one in
  `config/source_order.txt`. Use names without folders. Unlisted files come
  last, in name order. You can take a group of functions out of the middle
  and leave the rest together.
- **When moving a function**, take its `// @retail` marker with it. The new
  file need not be near the old one in the link order.
- **Keep the same compiler flags.** Check the `// @flags` line in the first
  30 lines of each file. If there is none, the checker uses `config/files.json`.
  Even one option can change the result.
  - [`particle_get_tag_interface`](../src/effects/particle_tag_interface.cpp)
    needs `/Ob1`. Without it, some callers make a call where retail inlines the function.
  - [`object_get_damage_info`](../src/weapons/object_damage_info.cpp) needs a file
    without `/Ob1`. Moving it into `damage.cpp`, which has `/Ob1`, also turns
    inlined code into calls.
  - `network_session_manager_get_active` has no floating point number and needs `/arch:SSE` all the same. The option
    also allows conditional moves (`cmovne`).
  - `array_fill_sixteen_longs` comes from a `/O2` file. In a `/O1` file it changes, and so does its caller.

  If no suitable file has the old flags, give the function a file of its own,
  as in [particle_tag_interface.cpp](../src/effects/particle_tag_interface.cpp).

  The port looks for `/arch:SSE` on the `// @flags` line too. If the option
  or the line is missing, the rounding pass defaults to x87 for all float arithmetic.
  Intermediate results can keep extra precision until stored. Changing this
  option can change [where the port rounds a float](../port/compat/docs/float_rounding.md)
  even if the console code still matches.

  From the repository root, run `python3 port/compat/same_code.py COMMIT`
  with the commit before the move. It compares the port's machine code in
  that commit and your checkout. Look for `0 differ, 0 in one only`.
  Inspect any differences. Moving a callee into or out of the caller's file
  can change the code without changing the result.
- **Keep the link order when renaming a file.** Change its name in place in
  `config/source_order.txt`. Reordering files can change the code for AI and
  for handing a network session to another host
  ([network_session_host_and_peers.cpp](../src/network/network_session_host_and_peers.cpp),
  [party_and_match_sessions.cpp](../src/network/party_and_match_sessions.cpp),
  [network_session_client.cpp](../src/network/network_session_client.cpp)).
- **When moving declarations, records or constants between headers**, check
  which files relied on another header to include them. Add the include where
  needed. Under LTCG, even the order in which the compiler sees declarations
  [can change the code](READING_THE_SOURCE.md#where-to-start).
- **Files with `/GL-` are compiled one by one.** This includes files in the
  physics library. If you split one, keep the definition of each inlined
  helper with its caller or put it in a header the caller includes.

Run `python tools/check.py` without addresses before and after the move.
[Compare the full reports](../CONTRIBUTING.md#working) to check that no
function lost its match.

## 5. Reading a compiler trace

These examples from @andrewnakas describe choices in traced variants of
functions that now match. The numbers belong to those variants.

| Function | Decision visible in the trace |
| --- | --- |
| `animation_blend_masked_inherited_frames` and `animation_overlay_masked_inherited_frames` | At the loop bottom the scheduler can put the EBX spill reload ahead of the ECX reload by height or ready time. |
| `bungienet_user_access_level_apply` | The request and kind tie at priority 20. A single priority unit changes the choice. |
| `new_hud_warning_icons_draw` | Both candidates have priority 162. The earlier definition gives the half height XMM4. Moving the other definition also changes product order. |
| `render_model_draw_with_nodes` | An in-place multiply contributes to the priority of the section index. The competing value gets its priority on a different pass. |
| `cache_files_open_slots` | The register choice for one temporary holding the write flags decides whether it uses ECX. |

### How these were measured

- A licensed VC 7.1, with c2 traced to print its operand ranks, coloring candidates (priority, tie stamp, pick) and
  frame packing.
- "Forcing a decision" means replaying the compile with one recorded decision changed and comparing bytes with retail.
