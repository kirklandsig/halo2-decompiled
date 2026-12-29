# Player input and unit actions

`players_update_spawns_and_actions` processes valid input for an active unit when control
is enabled. It calls `player_action_update_latches` to detect presses and releases, records
the action for hints and calls `player_perform_action_requests` to handle interactions.

A flip request for a valid vehicle target clears `k_use_pressed` (mask `0x04`) regardless
of whether the vehicle turns over. When `k_use_held` (mask `0x02`) is set, the player
first tries to use the target. Even a blocked seat counts as handled if the code identifies
the blocker. If the target handler returns false, the player tries to take a weapon in the
primary hand. Either handler returning true clears `k_use_held`. When any of the three
returns true, `player_perform_action_requests` sets `0x10` in the player's `flags_word`.

A secondary pickup tests `k_switch_held` (mask `0x20`) but clears `k_use_held` on success.
It sets `0x20` in `flags_word` and cancels the local player's pending weapon switch.
On a switch release the player drops the secondary weapon. The code tries to put it away
first, but that check always refuses a second weapon already in the hand. Dropping it sets the
same flag, cancels the local switch and clears `k_switch_released` (mask `0x80`).

On later ticks `player_action_update_latches` uses `0x10` to suppress the use flags
and `0x20` to suppress the switch flags. It suppresses the release itself before clearing
the corresponding bit in `flags_word`.

If `k_use_pressed` remains set and either hand holds a weapon, the function sets the
reload button, calls `simulation_event_send_weapon_reload` and clears `k_use_pressed`.

A unit with a parent and a seat index checks for boarding before checking for exit.
In a boarding seat after the entry animation, machines other than distributed clients
try to board. A grenade press requests a throw here if boarding fails or the machine
is a distributed client.

Either `k_use_pressed` or `k_use_held` (mask `0x06`) requests exit. The first second
of the seat entry animation blocks exit. A distributed client (mode 4) treats the
request as accepted but sends an event only for a locally controlled unit. Other
machines use request `0x1d` and check its result. Acceptance sets `0x10` in
`flags_word` and clears both use bits.

Outside multiplayer a unit without a parent builds up sprint ticks if the movement
input exceeds the minimum strength and falls inside the forward angle. Other input
adds rest ticks, which reduce sprint time. An airborne biped adds neither. Firing, throwing,
striking or crouching clears both counters. A reload, a zoom change or a hit reaction cuts
sprint time back to where the speed starts to rise. A unit with a parent or in multiplayer
resets both counters.

If either weapon is tracking, the player stores the target and marker and resets the
timer when the target exists and `k_aim_requires_target` is clear. Otherwise the
player keeps the stored pair until the elapsed time exceeds five seconds. If neither
weapon is tracking, the player clears the pair and timer immediately.

`players_update_spawns_and_actions` then passes the modified input to
`player_apply_unit_controls`. It converts yaw and pitch to a facing vector, accounts
for the seat, projects horizontal movement if the player walks on the ground and applies
the resulting control record.

## Actions already in progress

Bipeds and vehicles call `unit_action_advance_active_requests` before advancing their
animation channels. The function finds the action block once through `actions_offset`. It
scans types 0 through 59 in order. The two 32-bit words of `active` start four bytes into the
block. Each test reads the current bit, so a callback can affect a later type in the same pass.

| Update handler | Bit after the call | Contribution to the return value |
| --- | --- | --- |
| Missing | Left alone | None |
| Returns false | Cleared | None |
| Returns true | Left to the handler | True |

A false result can therefore coexist with active bits. The scan never visits bits 60 through 63.

The offset field sits at `0x346` in `s_unit_record`. Each request type has four callback
slots, named `perform`, `update`, `finished` and `interrupted`. Only `perform` is required.
The scan calls only `update`. A false return clears the bit without calling `finished`
from the scan.

[player_lifecycle.cpp](../../src/players/player_lifecycle.cpp) · [player_interaction.cpp](../../src/players/player_interaction.cpp) · [simulation_event_senders.cpp](../../src/network/simulation/simulation_event_senders.cpp)
[unit_request_ticks.cpp](../../src/characters/unit_request_ticks.cpp) · [unit_request_ticks.h](../../include/characters/unit_request_ticks.h) · [unit_request_dispatch.cpp](../../src/characters/unit_request_dispatch.cpp) · [unit_record.h](../../include/characters/unit_record.h)
