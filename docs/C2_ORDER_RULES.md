# Operand order, register ties and frame slots under c2 (VC 7.1)

We traced the c2 back end of the project's compiler (VC 7.1) on small test programs compiled with `/GL-`
and on a reduced build of the game with link-time code generation (LTCG). These rules describe what we
observed and which source changes affect the result. Counter-examples are welcome.

## 1. Commutative operand order (float add and multiply)

c2 sorts the operands of a commutative `ADD`/`MUL` by a rank, highest first, and the sort is stable.

**Ids follow the order of first appearance.** c2 assigns a symbol its id when it first encounters the symbol
in the function's intermediate language (IL). A declaration alone does not give it an id.

- In `a + b`, c2 visits `a` first.
- In `x += y`, c2 visits `y` first.
- A member first named inside an inlined helper gets a late id.
- An early initializer gives the variable an early id if the function later reads the initial value.
  In `projectile_trigger_explosion` at `0xfc330` (#2043), `real inverse_count = 1.0f;` comes before
  the declaration of `center`. After the loop, `inverse_count /= (real)definition->maximum_attached_count;`
  gives the scale factor. It ranks below the fields of `center`, so c2 loads each field first, as in retail.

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

**Temp ids are value-table entry numbers.**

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
- The review rules exclude changes whose only purpose is to shift a temporary's id.
- When a shared inline helper first refers to several members, the helper determines their order of first
  appearance. Changing that order in the helper affects every caller. See the calls to `dot3f` in
  `actor_find_open_direction` in [actor aim](../src/ai/actor_aim_and_gaze.cpp) and to `cross3f_staged` in
  `light_shape_build_projections` in [lights](../src/rendering/dynamic_lights.cpp).

## 2. Register colouring ties

When two values have equal priority for register allocation, c2 uses a number called the tie stamp
to decide which value gets a register first.

- c2 scans the block backwards. Each value's stamp depends on its **earliest definition in the block**.
  The value defined earlier gets the higher stamp and is considered first.
- Ids, first mentions and declaration order do not change it. A `/arch:SSE` probe with two equal-use float locals shows
  this: swapping the declarations or the operand order at the first use leaves the code, ids, priorities and stamps
  unchanged, while swapping the definitions swaps the stamps.
- For integer candidates, ids do not break colouring ties either.

## 3. Frame slots

- Each IL operand reference to a stack object counts 1, with no loop weighting.
- **Packing order:** c2 packs smaller objects first. Among objects of the same size, it packs those with
  more references first. If the counts also tie, the object that reached the final count first goes first.
- **Slot choice:** an object joins the most recently created slot it does not interfere with; otherwise it opens a new
  slot.
- **Interference is recorded at definition points, on one side only.** X's list holds the objects that are live at
  one of X's own stores. A slot refuses X if X's list holds a member of the slot, *or* a member's list holds X.
- **Layout:** frames of 0x80 bytes or less keep slot creation order. Larger frames sort slots by density
  (refs*1000/size, summed over the slot's sharers), densest lowest, with an unstable sort for equal densities.

To change which objects share a slot, change their packing order or their interference. An extra reference
can change the packing order, as can reaching a tied count earlier. A store while the other object is live
prevents the two from sharing a slot. Another option is to use one variable for both jobs.

## 4. Which file a function may stand in

Most functions compile to the same code in any file and at any place in the link order. Full checks of the whole
program (12,798 functions) show where that ends. Below, "changed" counts the functions that came out with other code.

- **A file may be cut in two or more pieces.** The pieces stand next to each other in `config/source_order.txt`. In
  one round 57 files gave away 221 functions, 182 of them to 52 new files: changed 0. A subject in the middle may
  leave too, and what stood around it stays one file.
- **A function may move to a file far away in the order.** In the same round 39 functions went to files that were
  there already, up to 711 places away: changed 0. Their place inside the new file did not matter.
- **The flags belong to the function.** 15 of these functions got other flags from their new file, with or without
  `/Ob1` or `/arch:SSE`, and stayed the same. Four did not:
  - `particle_get_tag_interface` has `/Ob1`. In a file without it, 38 callers change, at the old place in the order
    and elsewhere: the original has its code in line, and now they call it. With `/Ob1` it may stand 1,469 places
    away.
  - `object_get_damage_info` is the other way round. In the `/Ob1` file of the damage code, three callers change. They
    call it, and the original has it in line.
  - `network_session_manager_get_active` has no floating point number and needs `/arch:SSE` all the same. The option
    also allows conditional moves (`cmovne`).
  - `array_fill_sixteen_longs` comes from a `/O2` file. In a `/O1` file it changes, and so does its caller.

  The port reads the same line. In a file without `/arch:SSE` it rounds every step of float arithmetic as the float
  unit does ([float_rounding.md](../port/compat/docs/float_rounding.md)). A function with such arithmetic can keep its
  match in the other kind of file and still compute something else in the port.
  `python3 port/compat/same_code.py COMMIT` shows it. It also lists functions that differ without harm: a function
  they call came into their file or left it, or their constants have another place.

  When the check refuses the flags of the new file, the function goes to another file with its old flags or gets a
  small one, as in [particle_tag_interface.cpp](../src/effects/particle_tag_interface.cpp).
- **The order matters in two groups of functions that call each other.** With all 1,087 files of the whole-program
  pass in a random order, 42 functions change: the hand-over of a network session
  ([network_session_host_and_peers.cpp](../src/network/network_session_host_and_peers.cpp),
  [party_and_match_sessions.cpp](../src/network/party_and_match_sessions.cpp),
  [network_session_client.cpp](../src/network/network_session_client.cpp)) and what it reaches. With all files in the order of
  their addresses, 283 change, most of them in the characters' AI. With 60 or 200 files at random places, none did.
- **Declarations, records and constants move freely between headers.** A file then has to include the header that
  declares what it names. Some files got a name through another header and need an include of their own.
- **Files with `/GL-` are compiled one by one.** The physics library has these. They may be cut like the others (8
  functions, changed 0), but the compiler sees only what the file and its headers hold. A helper that a function has
  in line goes with it or into a header.

The full check has the last word: `python tools/check.py` without an address looks at the whole program.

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

- A licensed VC 7.1, with c2 traced to print its operand ranks, colouring candidates (priority, tie stamp, pick) and
  frame packing.
- "Forcing a decision" means replaying the compile with one recorded decision changed and comparing bytes with retail.
