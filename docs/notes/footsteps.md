# Footsteps

`biped_on_footstep_event` needs an animation state. Every event starts at full strength. A
valid slow movement channel reduces it by the movement blend fraction. The current effect
uses the unrounded strength. The biped saves the strength in `footstep_scale` in units of
1/127 for the next pivot.

Events 2 and 3 select markers 0 and 1. At 1.5 units per second or less, or below half
strength, they select effect 0. Otherwise bit 4 of the biped flags at `0x348` selects boost
effect 6 in place of effect 1.

Events 9 and 10 both use marker 2. Event 9 selects effect 3 and event 10 selects effect 7.

Playback for all four events requires walking mode and a `footstep_effects` tag.

## Movement and support

`biped_get_physics_mode` reads the byte at `0x3dc`. `biped_walker_is_airborne` requires
walking mode 1. `biped_is_airborne` also allows a fallen body in mode 3.

`biped_has_stable_support` rejects a saved support index of `NONE`. The index must match the
current support unless a platform carries the biped now or did on the previous tick.

[biped_footstep_events.cpp](../../src/biped_footstep_events.cpp) · [bipeds.cpp](../../src/bipeds.cpp) · [biped_airborne.cpp](../../src/biped_airborne.cpp) · [unit_actions.cpp](../../src/unit_actions.cpp) · [biped_airborne_walker.cpp](../../src/biped_airborne_walker.cpp) · [biped_platform_contact.cpp](../../src/biped_platform_contact.cpp)
