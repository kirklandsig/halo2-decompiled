# Flags and bombs

Team objectives use slots 0 through 7. Slot 8 is neutral. `ctf_objective_update` looks up the
carrier and state flags by slot. A missing slot ends the update. On a network client (mode 4)
only the local warnings run.

Outside mode 4 the game records the carrier in the results. An uncarried objective away from
home accumulates `unattended_ticks` while no eligible player is nearby. Carrying the item or
bringing it home resets the count.

The proximity check takes the first player whose unit lies strictly inside the pickup radius
and whose team qualifies. For a flag the player must belong to another team. For a bomb the
player must belong to the bomb's team. In neutral mode any team qualifies.

A nearby eligible player resets the count. Before resetting it, the game sends an event
naming the first eligible player it found if the item was unattended for more than four
seconds and no eligible player was nearby on the previous tick.
`ctf_objective_update` skips the check for a bomb at home. The overtime check can still run
it there. A planted bomb also counts nearby players even though nobody can pick it up.

Dropping an item away from home sets the countdown in seconds to `reset_time_low`, the low
16 bits of `reset_time`. Carrying it or bringing it home cancels the countdown. A nearby
eligible player pauses it unless the item is a fully charged bomb. Planting a bomb sets the
countdown to `bomb_fuse_time`, or 10 seconds if that setting is zero.

A tick counter measures each second. When it runs out the game subtracts one second from the
countdown. It clamps the result between zero and the larger of five seconds and the full
unsigned `reset_time` at offset `0x230` in the options. This also limits the bomb fuse.
At zero the game starts a return if the item is uncarried and registered in the world's
spatial clusters. Otherwise it reloads the tick counter and tries again a second later.

The game also checks whether the item lies below the first kill plane. It uses the carrier's
head position for a carried item. A plane height of zero or an item index of zero disables
the check. An item below the plane triggers a return event and a return.

Either return detonates a planted bomb unless the game is ending. The return clears the
timer and the ticks of the bomb's charge. Only if it finds a spawn marker does it move the
item home and clear its flags for away, planted and fully charged.

A flag can also go home when its team [touches it with touch return enabled](../../src/game_rules/ctf_touch_return.cpp)
or an opponent [captures it](../../src/game_rules/ctf_carrier_scoring.cpp).

The flag owner's local players see icon 6 when the flag is held or 5 when it is dropped.
A planted bomb warns local players on the target team with icon 8. The target is the
highest-numbered team with players and a goal less than 0.3 units from the bomb.
If no team qualifies, nobody sees the warning.

[ctf_assault_engine.h](../../include/game_rules/ctf_assault_engine.h) · [ctf_assault.cpp](../../src/game_rules/ctf_assault.cpp)
