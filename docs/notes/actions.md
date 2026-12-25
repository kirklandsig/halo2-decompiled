# Player input and unit actions

`player_apply_unit_action` changes the action as it goes. A successful flip clears flag 4. Using
the target gets the first chance at flag 2. If the flag stays set, the next test can use it to
pick up a weapon. Success also sets bit mask `0x10` in the player's `flags_word`.

A seated unit can request an exit through a simulation event in mode 4 or through request `0x1d`
locally. On foot outside multiplayer the function counts sprint ticks. A tracking weapon can
retain a lost target until the elapsed time exceeds five seconds.

The similarly named `player_apply_action_to_unit` builds a control record. It converts two
angles to a facing vector, accounts for the seat, projects movement and applies the controls.

## Actions already in progress

`unit_action_advance_active_requests` finds the action block once through `actions_offset`. It
scans types 0 through 59 in order. The two 32-bit words of `active` start four bytes into the
block. Each test reads the current bit, so a callback can affect a later type in the same pass.

| Update handler | Bit after the call | Contribution to the return value |
| --- | --- | --- |
| Missing | Left alone | None |
| Returns false | Cleared | None |
| Returns true | Left to the handler | True |

A false result can therefore coexist with active bits. The scan never visits bits 60 through 63.

The offset field sits at `0x346` in `s_unit_record`. The request table has four callbacks per
type, named `perform`, `update`, `finished` and `interrupted`. Only the update callback runs in
this scan.

Two details matter when several requests arrive together. Flag 4 can still request a
reload if the flip leaves it set and the unit has a weapon. Picking up a secondary weapon
tests `0x20` but clears flag 2. This path also clears the weapon view and sets `0x20` in
the player's flags.

[player_lifecycle.cpp](../../src/player_lifecycle.cpp) · [player_interaction.cpp](../../src/player_interaction.cpp) · [unit_request_ticks.cpp](../../src/unit_request_ticks.cpp) · [unit_request_dispatch.cpp](../../src/unit_request_dispatch.cpp) · [unit_record.h](../../include/unit_record.h)
