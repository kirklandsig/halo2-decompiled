# Footsteps

`object_play_animation_event` passes a biped's frame event to `biped_on_footstep_event`
unless it handles the event as a tagged sound or effect. The biped needs an animation state.

Every event starts at full strength. If the slow movement channel has both a graph and an
animation, the game subtracts the adjusted movement blend fraction from 1. The current
effect uses the unrounded strength. The biped multiplies it by 127, drops the fractional
part and saves the byte in `footstep_scale`.

`biped_play_pivot_effect` starts a timer during a step or while the biped is airborne.
During idle or a turn, once the timer exceeds 0.1 seconds, it requests a pivot effect
at the saved strength in units of 1/127. A turn can also trigger a pivot
at full strength on frame zero or without a valid base animation. Both paths clear the
saved byte after requesting the effect.

Events 2 and 3 select contact points 0 and 1. At 1.5 units per second or less, or below
half strength, they select effect 0. The speed includes vertical motion. Otherwise they
select effect 1. The code has boost effect 6 for a biped with the sprint bit set (bit 4 of
`biped_flags` at `0x348`), but `biped_apply_physics_movement` clears it before animation advances
on foot. Riders skip that call.

Events 9 and 10 both select contact point 2. Event 9 selects effect 3 and event 10 selects
effect 7.

Playback for all four events requires walking mode and a `footstep_effects` tag.
With physics active, the game uses the contact point's marker or the biped's position if
the marker is missing. With physics inactive, the biped must have no parent and a root
node. A downward probe from 0.1 units above that node must hit a surface.

## Movement and support

`biped_get_physics_mode` reads the byte at `0x3dc`. `biped_walker_is_airborne` calls
`biped_is_airborne` only in walking mode 1. `biped_is_airborne` also accepts fallen
mode 3, whether or not the ragdoll is active.

Both tests require the airborne flag, no parent and a body that is not at rest. The
airborne counter must reach 0.18 seconds rounded to whole ticks.

`biped_has_stable_support` rejects `NONE` in `settled_carrier_index`, the saved support
index. It must match `carrier_object_index`, the current support, unless a platform carries
the biped on this tick or carried it on the previous tick.

[machine_object_type.cpp](../../src/objects/machine_object_type.cpp) · [biped_footstep_events.cpp](../../src/characters/biped_footstep_events.cpp) · [bipeds.cpp](../../src/characters/bipeds.cpp) · [biped_airborne.cpp](../../src/characters/biped_airborne.cpp) · [unit_actions.cpp](../../src/characters/unit_actions.cpp) · [biped_airborne_walker.cpp](../../src/characters/biped_airborne_walker.cpp) · [biped_platform_contact.cpp](../../src/characters/biped_platform_contact.cpp)
