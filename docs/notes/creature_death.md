# Creature death

For a creature, `damage_build_object_report` passes the damage report and the flags
that record the outcome of the hit to `creature_on_lethal_damage`. Only when bit 0
(`k_damage_result_body_depleted`) is set can the creature start its death timer or
notify its controller.

The creature's tag gives the minimum and maximum death times in seconds. If either
is positive, the creature advances the deterministic random seed. It multiplies the
high 16 bits of the updated seed by 1/65535 to get a fraction from zero to one,
inclusive. The creature uses that fraction to interpolate between the two death
times. It multiplies the result by the tick rate, rounds to an integer with `fistp`
and stores the count as a short in `destruction_ticks`. A delay that rounds to zero
leaves the timer off.

After the timer check, a creature with a controller calls `creature_controller_on_death`
even when neither time is positive. It passes the creature's object index, the category
from the damage effect's tag and the damage owner's object index from the report.

The controller type selects the recipient. Type 0 passes all three values to the swarm.
Type 1 only tells the flock which member died.

`creature_update` advances the timer only if the creature has a physics component.
It skips a zero count. Otherwise it decrements the count and calls
`damage_destroy_object` when the result reaches zero or below.

[creature_object_type.cpp](../../src/characters/creature_object_type.cpp) · [damage.cpp](../../src/weapons/damage.cpp) · [creature_controller_events.cpp](../../src/ai/swarms/creature_controller_events.cpp)
