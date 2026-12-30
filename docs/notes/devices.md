# Switches and light fixtures

A switch asks its position group to change the target value shared by the devices
that follow the group. The switch's definition supplies the prompt that the player sees.

The scenario numbers text overrides for the heads-up display from 1, with 0 for none.
`control_place_from_scenario` subtracts one to get the text index, so -1 means no override.
Nothing reads that index later.
`control_touched_by_unit` activates controls whose trigger is 0 (touch). A control without a
position group makes no request. A toggle tests the group's target value even while the
device is moving.

| Control | Requested group value |
| --- | --- |
| Toggle | 0 above half, 1 otherwise |
| On | 1 |
| Off | 0 |
| Call | The definition's `call_value` |

The group clamps the request to the range 0 to 1. It rejects an unchanged value or a second
change to a group limited to one change per reset.

On success the control selects the on effect for a request above half and the off effect
otherwise. On rejection it selects the denial effect. Each can be an effect, a sound or
nothing.

`light_fixture_place_from_scenario` copies the color, intensity, falloff angle and cutoff angle
in order. The color starts at `0x3c` in the [placement](object_positions.md#placement-in-a-map)
(`s_scenario_light_fixture_view`, `0x54` bytes) and `0x1cc` in the fixture. The groups
for power and position come from `device_apply_scenario_placement`, which runs first for every
device.

[device_control.cpp](../../src/objects/device_control.cpp) · [scenario_light_fixtures.cpp](../../src/objects/scenario_light_fixtures.cpp)
