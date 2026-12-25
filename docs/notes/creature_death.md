# Creature death

`damage_build_object_report` passes the damage report to `creature_on_lethal_damage`. Bit 0 of
the flags gates both the timer and the controller notice.

If either death time in the tag is positive, the creature takes a sample from the
deterministic seed. The high 16 bits of the updated seed divided by 65535 give a fraction
between the two times, including the endpoints. The code multiplies seconds by the tick rate
and rounds with `fistp` before storing `destruction_ticks` as a short. If the sample rounds to
zero, `creature_update` skips the countdown entirely.

A creature with a controller also reports the damage category and the owner's object index. This
happens even when neither time is positive.

`creature_controller_on_death` dispatches by controller type. Type 0 passes the category
and attacker to the swarm. Type 1 only tells the flock which member died.

[creature_object_type.cpp](../../src/creature_object_type.cpp) · [damage.cpp](../../src/damage.cpp) · [creature_controller_events.cpp](../../src/creature_controller_events.cpp)
