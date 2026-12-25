# Flags and bombs

Team objectives use slots 0 through 7. Slot 8 is neutral. `ctf_objective_update` looks up the
carrier and state flags by slot. A missing slot ends the update. On a network client (mode 4)
only the local warnings run.

Outside mode 4 the game records the carrier in the results. An uncarried objective away from
home accumulates `unattended_ticks` while no eligible player is nearby. A nearby player resets
the count. An arrival after more than four unattended seconds can send an event naming that
player. The game skips this proximity check for a bomb at home.

Dropping an item away from home sets the countdown to `return_time`. Carrying it or bringing
it home cancels the countdown. A nearby player pauses it unless the bomb is armed.

A tick counter measures each second. When it runs out the game subtracts one second from the
countdown. It caps the result at the larger of five seconds and the 32-bit value at offset
`0x230` in the options. At zero the game returns an uncarried item in the clusters. When the
timer returns a planted bomb, it detonates unless the game is ending.

Crossing the kill plane sends a return event and takes the object home. For flags the owning
team's local players see icon 6 when held or 5 when dropped. A planted bomb warns the target
team with icon 8.

[game_engine_markers.h](../../include/game_engine_markers.h) · [ctf_assault.cpp](../../src/ctf_assault.cpp)
