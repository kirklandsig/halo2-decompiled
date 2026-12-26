# Attached lights and liquid arcs

## Lights

Lights and liquids have separate pools. Both use records of `0x110` bytes. The light
pool holds 350 entries and the liquid pool holds 64. Each liquid has space for three
noise records of 80 bytes each.

An attached light follows its marker or parent node. A light created by an effect on a node takes its position and axes relative to that node. The cluster
partition uses the light's bounding sphere.

`light_update_color_and_intensity` blends the colours and intensity using an object function
or a lifetime curve. Without either, it takes the second colours and intensity. Scale still
controls the radius blend. Camouflage on the root unit dims both colours unless mask `0x80` is
set. A light counts as lit only with its enable bit set, a positive radius and some colour.

## Liquid arcs

A liquid consists of one or more arcs drawn as strips of sprites. `liquid_create_or_retarget` needs a marker
name for creation. Kind 2 never returns a new liquid. On a projectile it finds kind 1 liquids in
the owner's object tree, moves their endpoints to the projectile and restarts the fade.

Only pass zero queues a liquid. A weapon in first person supplies its own marker. Kind 0 keeps
its opacity and uses time -1 to skip ageing. Other liquids fade over a third of a second. An
item held in hand can show a liquid even when its parent is hidden.

`liquid_draw` draws up to eight copies per arc. A nonzero cone angle spaces the copies evenly
around the marker's forward axis. Kind 1 uses the supplied endpoint and skips the collision
trace. Other arcs can stop at the first surface hit.

The fraction of the arc's length reached, clamped to the range 0 to 1, controls amplitude
and opacity. Each strip has its own colour, size and opacity curves.

`liquid_build_noise_arc` halves the spacing at each finer level. Blending three consecutive
seeds keeps the line moving smoothly across a phase wrap. A phase advances its seed only once
even if several cycles elapse. Arcs without an instance advance shared noise by 1/30 second.
The shared state starts at zero. `liquid_noise_advance` randomizes it only if
`g_liquid_shared_noise_randomized` is already true. The only assignment of true is inside
that same test.

[dynamic_lights.cpp](../../src/dynamic_lights.cpp) · [liquids.cpp](../../src/liquids.cpp) · [liquid_draw.cpp](../../src/liquid_draw.cpp)
