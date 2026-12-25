# Flags and bombs

`ctf_objective_update` uses the objective slot to find the carrier and the team's flags. A
missing slot ends the update. The return setting has a five-second minimum. Mode 4 skips the
main timer block. The local warnings sit outside that block.

The game records the carrier in the results. An uncarried objective away from home accumulates
`unattended_ticks` while no eligible player is nearby. A nearby player resets the count. An
arrival after more than four unattended seconds can send an event naming that player. The game
skips this proximity check for a bomb at home.

The return countdown has a seconds field and a tick counter. Carrying the item or bringing it
home cancels the countdown. A nearby player normally pauses it, but an armed bomb keeps
counting. When the tick counter reaches zero the game subtracts a second. At zero seconds the
timer can return an uncarried item in the clusters. Otherwise it reloads a second of ticks.

Crossing the kill plane sends a return event and takes the object home. For flags the owning
team's local players see icon 6 when held or 5 when dropped. A planted bomb warns the target
team with icon 8.

Objective analysis by @mrv777.

[ctf_assault.cpp](../../src/ctf_assault.cpp)
