# Switches and light fixtures

The scenario numbers HUD string overrides from 1, with 0 for none.
`control_place_from_scenario` subtracts one to get the control's index.
`control_touched_by_unit` activates controls whose trigger is 0 (touch). A control without a
target group makes no request.

| Control | Requested group value |
| --- | --- |
| Toggle | 0 above half, 1 otherwise |
| On | 1 |
| Off | 0 |
| Call | The definition's `call_value` |

Exactly half counts as off. A successful request plays the on effect only above half. A rejected
request plays the denial effect.

`light_fixture_place_from_scenario` copies the colour, intensity, falloff angle and cutoff angle
in order. The colour starts at `0x3c` in the placement and `0x1cc` in the fixture. The callback
does no group lookup.

[device_control.cpp](../../src/device_control.cpp) · [scenario_light_fixtures.cpp](../../src/scenario_light_fixtures.cpp)
