# Creature death

`damage_build_object_report` passes the damage report and the accumulator's flags to
`creature_on_lethal_damage`. Only when bit 0 (`k_damage_result_body_depleted`) is set
can the creature start its death timer or notify its controller.

If either death time in the tag is positive, the creature takes a sample from the
deterministic seed. Dividing the high 16 bits of the updated seed by 65535 gives a fraction
from zero to one, inclusive. The creature uses that fraction to interpolate between the
two death times. It multiplies the result by the tick rate, rounds with `fistp` and stores
the count as a short in `destruction_ticks`.

`creature_update` skips a zero count. Otherwise it decrements the count and calls
`damage_destroy_object` when the result reaches zero or below.

A creature with a controller also reports the damage category and the owner's object index. This
happens even when neither time is positive.

`creature_controller_on_death` dispatches by controller type. Type 0 passes the category
and attacker to the swarm. Type 1 only tells the flock which member died.

[creature_object_type.cpp](../../src/creature_object_type.cpp) · [damage.cpp](../../src/damage.cpp) · [creature_controller_events.cpp](../../src/creature_controller_events.cpp)
