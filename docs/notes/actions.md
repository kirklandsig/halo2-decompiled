# Player input and unit actions

`player_apply_unit_action` changes the action as it goes. A successful flip clears flag 4. Using
the target gets the first chance at flag 2. If the flag stays set, the next test can use it to
pick up a weapon. Success also sets bit mask `0x10` in the player's `flags_word`.

A secondary pickup tests `0x20` but clears flag 2. Success clears the weapon view and sets
`0x20` in `flags_word`.

On later ticks `player_action_update_latches` uses these two bits to suppress the
corresponding input until release.

If flag 4 remains set and either hand holds a weapon, reload consumes the flag. The seat exit
check then tests mask 6. The first second of seat entry blocks exit. A network client (mode 4)
sends a simulation event. Other machines use request `0x1d`.

On foot outside multiplayer the function counts sprint ticks. A tracking weapon can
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

[player_lifecycle.cpp](../../src/player_lifecycle.cpp) · [player_interaction.cpp](../../src/player_interaction.cpp) · [unit_request_ticks.cpp](../../src/unit_request_ticks.cpp) · [unit_request_dispatch.cpp](../../src/unit_request_dispatch.cpp) · [unit_record.h](../../include/unit_record.h)
