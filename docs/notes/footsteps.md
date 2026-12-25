# Footsteps

`biped_on_footstep_event` needs an animation state. Events 2 and 3 select markers 0 and 1.
Events 9 and 10 both select marker 2 and always use effects 3 and 7 respectively.

For a normal step the biped starts at full strength. A valid second channel reduces that by the
movement blend fraction. The biped stores the strength in `footstep_scale` in units of 1/127.

At 1.5 units per second or less, or below half strength, effect 0 wins. Otherwise bit 4 of
`state_flags` selects the boost effect 6 in place of effect 1. The comparison uses squared
speed, so the constant in the code is 2.25.

## Movement and support

See the biped code by @Banshee64 and `biped_get_physics_mode` by @BrassMonkey71.

The mode comes from the byte at `0x3dc`. In @BrassMonkey71's `biped_walker_is_airborne` the
biped must be in walking mode 1. The broader airborne test also allows a fallen body in mode 3.
In @BrassMonkey71's `biped_has_stable_support` the saved support index must exist. It must still
match unless a platform carries the biped now or did on the previous tick.

[biped_footstep_events.cpp](../../src/biped_footstep_events.cpp) · [bipeds.cpp](../../src/bipeds.cpp) · [unit_actions.cpp](../../src/unit_actions.cpp) · [biped_airborne_walker.cpp](../../src/biped_airborne_walker.cpp) · [biped_platform_contact.cpp](../../src/biped_platform_contact.cpp)
