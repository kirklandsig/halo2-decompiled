# Player input and unit actions

`player_apply_unit_action` clears input bits as it handles them. A successful vehicle flip
clears `k_use_pressed` (mask `0x04`). When `k_use_held` (mask `0x02`) is set, the player
first tries to use the target. If that fails, the player tries to pick up a weapon instead.
Either success clears `k_use_held`. All three successes set `0x10` in the player's `flags_word`.

A secondary pickup tests `k_switch_held` (mask `0x20`) but clears `k_use_held` on success.
It sets `0x20` in `flags_word` and cancels the local player's pending weapon switch.

On later ticks `player_action_update_latches` uses these two bits to suppress the
corresponding input until release.

If `k_use_pressed` remains set and either hand holds a weapon, reload clears that bit.
The seat exit check then accepts either `k_use_pressed` or `k_use_held` (mask `0x06`).
The first second of the seat entry animation blocks exit. A network client (mode 4)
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
