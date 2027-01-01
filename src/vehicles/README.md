# Vehicles: wheels, hover points, steering and flipping

A vehicle's drive acts on its main rigid body. Its *definition* in the map sets how it drives.
A *hover point* on the root node casts a ray down and can push along the ground normal.
A *friction point* or *contact*, such as a wheel,
bears weight and resists sliding. Both sit at *markers*, named places on the model.

## How it works

1. [`player_control_read_gamepad`](../players/player_control_gamepad_input.cpp) reads the sticks.
   [`player_apply_unit_controls`](../players/player_interaction.cpp) sets the driver's controls.
   [`unit_update_control_input`](../characters/unit_object_type.cpp) copies them to the vehicle when the seat animation allows.
2. [`vehicle_on_simulation_tick`](vehicles.cpp) runs for active, awake vehicles before physics or, if deferred, afterward.
   It skips the drive on attached vehicles and those with fixed motion. At rest it skips the drive unless a control prevents sleep.
   Destruction disables the drive only for flight and slope-sensitive skating.
3. [`vehicle_update_controls`](vehicles.cpp) turns the input into braking, boost and steering. Then
   [`vehicle_prepare_physics_state`](vehicle_physics_setup.cpp) reads the body's mass and motion and finds where the wheels
   and hover points are now and which wheels are destroyed.
4. The *drive* for the vehicle's type sets the wheels' speed and direction, or a thrust. There are five: a differential drive,
   which runs its two sides at different speeds, steered wheels, hover, skating (gliding on hover points with changing grip)
   and flight. In [vehicles.cpp](vehicles.cpp), the first two use `vehicle_update_engine` for engine and gears.
   For flight, `vehicle_update_flight_physics` calculates thrust, lift and the torque that steers and banks the vehicle.
5. [`vehicle_compute_ground_forces`](vehicle_ground_forces.cpp) adds up what the ground does. A hover point reaches full compression
   within one radius of the ground. A wheel pushes back when it is pressed in, and its friction works against *slip*, the
   part of its motion that rolling does not explain. Braked or locked wheels resist rolling too.
6. [`vehicle_apply_physics_step`](vehicle_physics_step.cpp) uses mass and inertia to update velocities. It applies
   the parking brake only if the contacts can hold. The [physics world](../physics/README.md) then moves it like any other body.
7. After the drive, the vehicle updates its ground effects, the animation of its suspension and its time in the air.

**Tricks.** A flying vehicle can roll or loop. [`vehicle_start_trick`](vehicle_trick_start.cpp) starts it, for a player, a
character steered by the game or a message from the network.

### When is a vehicle overturned?

[`vehicle_is_overturned`](vehicle_overturn_test.cpp) compares `up.k`, the vertical part of the vehicle's up axis,
with `cos(1.5707964f - minimum_up_angle)`. The vehicle counts as overturned only **below** that value.
The [player control settings](../../include/players/player_control_gamepad_input.h) give the minimum angle
above horizontal in radians. The test needs no ground contact.

[`player_evaluate_vehicle_interaction`](../players/player_interaction.cpp) can offer a nearby player a flip
if the vehicle still has body vitality, has no driver and is not already flipping.
[`unit_action_vehicle_flip`](../characters/unit_actions.cpp) picks the axis and direction.
[`vehicle_update_flip_recovery`](vehicles.cpp) stops the spin request when `up.k` exceeds 0.9 or two seconds pass.

## Where to start

- [vehicles.cpp](vehicles.cpp) shows the whole tick in `vehicle_on_simulation_tick`.
- [vehicle_ground_forces.cpp](vehicle_ground_forces.cpp) and the note on [wheels and hover
  points](../../docs/notes/wheels_and_hover_points.md) explain lift and friction.
- [vehicle_tag_definition.h](../../include/vehicles/vehicle_tag_definition.h) lists what can be set for a kind of vehicle.
- [physlib_contact_queries.cpp](../physics/physlib_contact_queries.cpp) shows how the ground below rays and wheels is
  found.
- [Characters](../characters/README.md) cover seats, getting in and out and who controls what.
- [Behaviors](../ai/behaviors/README.md) show how characters steered by the game use vehicles.

## The files

### Driving

| File | What it holds |
| --- | --- |
| [vehicles.cpp](vehicles.cpp) [.h](../../include/vehicles/vehicles.h) | Creates vehicles and updates steering, engines, suspension, flight, tricks and animations |
| [vehicle_physics_setup.cpp](vehicle_physics_setup.cpp) [.h](../../include/vehicles/vehicle_physics_setup.h) | Locates wheels and hover points, checks damage and positions the ground search box |
| [vehicle_ground_forces.cpp](vehicle_ground_forces.cpp) [.h](../../include/vehicles/vehicle_ground_forces.h) | Calculates lift, support, friction, wheel slip and whether the parking brake can hold |
| [vehicle_physics_step.cpp](vehicle_physics_step.cpp) [.h](../../include/vehicles/vehicle_physics_step.h) | Applies forces and braking to velocity and marks sliding or unsupported contacts |

### Ground contact

| File | What it holds |
| --- | --- |
| [vehicle_sphere_shapes.cpp](vehicle_sphere_shapes.cpp) [.h](../../include/vehicles/vehicle_sphere_shapes.h) | Builds a numbered list of sphere sets for vehicle friction points |
| [vehicle_contact_bounds.cpp](vehicle_contact_bounds.cpp) [.h](../../include/vehicles/vehicle_contact_bounds.h) | Copies the optional contact box limits from the vehicle definition |
| [physlib_vehicle_query_bounds.cpp](physlib_vehicle_query_bounds.cpp) [.h](../../include/vehicles/physlib_vehicle_query_bounds.h) | Transforms the local contact box into world bounds and moves the query volume |
| [vehicle_contact_impacts.cpp](vehicle_contact_impacts.cpp) [.h](../../include/vehicles/vehicle_contact_impacts.h) | Finds or creates wheel impacts for effects and sounds, even without slip |

### Flips, tricks and riders

| File | What it holds |
| --- | --- |
| [vehicle_overturn_test.cpp](vehicle_overturn_test.cpp) [.h](../../include/vehicles/vehicle_overturn_test.h) | Tests whether a vehicle tilts far enough to offer the flip action |
| [vehicle_trick_start.cpp](vehicle_trick_start.cpp) [.h](../../include/vehicles/vehicle_trick_start.h) | Starts a roll or loop, resets its timer and requests a network update |
| [vehicle_seat_impulse.cpp](vehicle_seat_impulse.cpp) [.h](../../include/vehicles/vehicle_seat_impulse.h) | Pushes a vehicle down by a rider's scaled weight on entry or exit if the vehicle has a parent |

### Records and declarations

| File | What it holds |
| --- | --- |
| [vehicle_ray.h](../../include/vehicles/vehicle_ray.h) | A collision ray, its nearest hit fraction and the surface normal |
| [vehicle_tag_definition.h](../../include/vehicles/vehicle_tag_definition.h) | Vehicle controls, gears, steering limits, hover points and ground contact settings |
