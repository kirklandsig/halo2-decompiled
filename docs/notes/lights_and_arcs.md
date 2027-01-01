# Attached lights and liquid arcs

## Lights

Lights and liquids have separate pools. Both use records of `0x110` bytes. The light
pool holds 350 entries and the liquid pool holds 64. Each liquid has space for three
noise records of 80 bytes each.

A marker is a named position and orientation on an object. When `light_connect_to_map`
places a lit attachment, it tries the first-person weapon marker if the light requests
one. Otherwise, or if that lookup fails, it uses the object's marker.

An effect can attach a light to a node of the object's model. It supplies the position
and axes relative to that node. `light_connect_to_map` transforms them into world
coordinates. It uses the light's bounding sphere to find the clusters, or regions of
the map, that the light reaches.

`light_update_color_and_intensity` chooses a blend fraction for each light.

- A marker attachment takes the value of a named object function.
- Otherwise, a light with a lifetime uses its scale times one minus the value of the
  transition curve at the elapsed fraction of its lifetime.
- Other lights use their scale as the fraction.

The first two cases blend between two sets of colors and intensities. The last takes
the second set directly. All three use the fraction to blend the two radius scales.

Animation can change the primary color and intensity. Camouflage on the topmost
parent, if it is a unit, then dims both colors unless the light definition has bit
`0x80` set. The function clamps the color channels to 0 through 1 and doubles the
intensity before clamping it to 0 through 4.

A light counts as lit if its enable bit is set, its radius scale (`frame.radius_scale`) is
positive and either color has a nonzero channel. The test ignores intensity.

## Liquid arcs

A liquid draws its arcs as strips of sprites. `liquid_create_or_retarget` needs a
nonzero marker name to create an instance. The liquid definition selects its behavior.

- Kind 0 starts invisible. An effect sets its opacity, clamped to 0 through 1.
- Kind 1 draws toward a target point, initially the origin. Its fade starts at game
  time zero. After the first third of a second of the game, a new instance is invisible
  until a projectile restarts its fade.
- Kind 2 always returns `NONE`. On a projectile with a valid owner, it searches the
  attachment tree from the owner's topmost parent. It sets each kind 1 liquid in that
  tree to end at the projectile's current position and restarts its fade.

`liquids_submit_visible` skips a liquid if its object or any parent is hidden or marked
for deletion. An item held in hand is exempt from this check.

`liquid_submit_for_draw` queues active instances only on pass zero. It needs an object,
a marker and positive opacity. In first person it looks for the marker on the weapon
or arms model.
Otherwise it looks on the object. Kind 0 keeps its assigned opacity and uses time -1
to skip the age test. Other instances fade from full opacity to zero over a third of
a second of game time.

[`object_submit_attachments`](../../src/rendering/render_lights_shadows_sky.cpp) can
also queue a liquid directly on pass zero, without an instance. It queues one draw
at full opacity for each matching marker it finds on the object, up to 65.

`liquid_draw` draws up to eight copies per arc. With a nonzero cone angle and
`k_liquid_arc_use_marker_up_flag` set, it spaces endpoints evenly around the marker's
forward axis. With the flag clear it uses world up, so all copies of a vertical arc
can coincide. A nonzero period rotates the copies together.

Kind 1 replaces every calculated endpoint with the supplied point and skips the collision
trace. Other arcs trace only if `k_liquid_arc_collide_flag` is set. A hit shortens the
arc to the nearest surface. The trace ignores the source object for a liquid instance.

The input to the arc's amplitude and opacity curves starts at 1. Kind 1 uses the distance
to the target divided by the specified length if that length is positive. A collision
uses the fraction of the traced line reached. The renderer clamps the curve input to
0 through 1. A distant target can still extend the arc beyond its specified length.

The liquid fades with camera distance if the far distance exceeds the near distance.
Each strip varies its color and size along its length. Its opacity curves use two inputs. One
is the strip index plus the seconds on a clock that runs with the arc's noise. The other is the
absolute dot product of the camera and marker forward axes.

Noise displaces points along the arc. `liquid_build_noise_arc` halves the sample spacing
at each finer level. Each level has a phase that runs from zero to one cycle. Blending
samples from three consecutive seeds keeps the line moving smoothly as the phase wraps.
A phase advances its seed only once per update even if several cycles elapse.

`liquids_update` advances each active instance's noise by the time step in seconds.
Without an instance, `liquid_draw` advances shared noise by 1/30 second once per arc
with at least one strip and one copy.
The shared state starts at zero. `liquid_noise_advance` randomizes it only if
`g_liquid_shared_noise_randomized` is already true. The only assignment of true is inside
that same test.

[dynamic_lights.cpp](../../src/rendering/dynamic_lights.cpp) · [liquids.cpp](../../src/effects/liquids.cpp) · [liquid_draw.cpp](../../src/effects/liquid_draw.cpp)
