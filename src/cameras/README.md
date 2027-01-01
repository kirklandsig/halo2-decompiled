# The view of a player: cameras, arms and weapons

Each of the four [local user slots](../players/README.md) on this machine has a camera. It can look through the eyes of the player's
*unit*, a biped or vehicle, or follow the unit from outside. After a death it can watch the player's old unit or another player.
In a cutscene a script moves it.
The camera code has two parts. A camera *mode* decides each frame what the view should be and writes that into a command. The
*observer* moves the view there, smoothly or at once. In first person the game also draws the player's arms, the weapon in each hand
and, on some models, the body only when the player looks down far enough.

## How it works

1. **Choosing a mode.** After the ticks of a frame, [`camera_modes_update`](camera_modes.cpp) visits each local user with a player.
   [`camera_choose_unit_view`](camera_modes.cpp) picks first person unless the unit's seat asks for the following camera, always or
   only while the unit gets in or out. With a positive time scale and no script in control, a player whose unit is gone
   gets the spectator camera. In the campaign, this does not happen before the first spawn.
   [`camera_scripting_set_enabled`](camera_modes.cpp) can switch all cameras to scripted mode.
   Only the first local slot with a player runs the scripted camera update.
2. **First person.** [`camera_apply_player_look`](unit_cameras.cpp) takes the player's view angles from
   [player_control_view.cpp](../players/player_control_view.cpp) and looks from the unit's eyes. A vehicle seat can instead use
   the position and direction of a named point on the vehicle, the camera marker. Zoom narrows the field of view.
3. **Following.** [`player_control_get_camera`](../players/player_control_view.cpp) starts at the rider's eyes.
   A third-person steering seat uses [the root body's center of mass](../characters/unit_eye_position.cpp)
   or, without a body, the vehicle's position.
   As the player looks up or down, [`camera_follow_update`](unit_cameras.cpp) picks a distance and offset
   along a *track*, a list of places around the unit or vehicle.
4. **Spectator.** [`camera_spectator_initialize`](camera_director_and_spectator.cpp) picks a random angle and distance.
   It tries the player's current unit, then the previous one, then another player. Outside multiplayer the camera can also watch scenery.
   [`camera_spectator_on_update`](camera_director_and_spectator.cpp) normally looks for another target after 3 seconds,
   or 15 in multiplayer. Once more than a second has passed, a new press of A can start the search early.
5. **The observer.** [`camera_observer_submit_command`](../maps/resource_requests.cpp) stores the command, and
   [`camera_observer_update_all`](../maps/resource_requests.cpp) moves the view toward the position and orientation in the command.
   `camera_observer_build_view` places the camera. [`camera_shorten_distance_for_walls`](camera_observer_motion.cpp) can pull it closer
   unless the command says to ignore walls.
   In first person and in scripted views, the kicks and shakes of [camera_effects.cpp](../effects/camera_effects.cpp) come on top
   unless an active game is paused.
6. **Arms and weapons.** Each tick, [`first_person_users_tick_all`](first_person_users.cpp) compares both hands with the unit's
   weapons and rebuilds the slot for each hand whose weapon has changed. [`first_person_user_animate_weapons`](first_person_users.cpp)
   then updates sway and recoil and advances the animations. When the weapon fires, reloads or is drawn,
   [`first_person_weapon_play_state`](first_person_users.cpp) requests the animation.
   The renderer asks [`first_person_weapons_get_models`](first_person_users.cpp) for the models to draw.

## Where to start

- [camera_modes.cpp](camera_modes.cpp) shows when the game changes cameras.
- [unit_cameras.cpp](unit_cameras.cpp) shows how eyes, seat and view angles give a camera position.
- [camera_command.h](../../include/cameras/camera_command.h) shows all that a camera can ask of the observer.
- [camera_observer_motion.cpp](camera_observer_motion.cpp) shows how a view moves and stays clear of walls.
- [first_person_users.cpp](first_person_users.cpp) follows a weapon from the unit's hand to the pose on screen.
- [camera_free_and_orbit.cpp](camera_free_and_orbit.cpp) has two cameras that the game never selects.

[Rendering](../rendering/README.md) draws the views. The heads-up display is in [menus_and_screens/hud](../menus_and_screens/hud/README.md).

## The files

### Choosing and positioning a camera

| File | What it holds |
| --- | --- |
| [camera_modes.cpp](camera_modes.cpp) [.h](../../include/cameras/camera_modes.h) | Switches local players between first person, following, spectator and scripted views and has an unused director mode |
| [unit_cameras.cpp](unit_cameras.cpp) [.h](../../include/cameras/unit_cameras.h) | Places first-person and following cameras as players look around on foot or aboard vehicles |
| [biped_camera_pitch.cpp](biped_camera_pitch.cpp) [.h](../../include/cameras/biped_camera_pitch.h) | Shifts the viewpoint toward the saved camera marker offset, or the head offset if the marker is missing, as the player looks down |
| [unit_view_scaling.cpp](unit_view_scaling.cpp) [.h](../../include/cameras/unit_view_scaling.h) | Calculates magnification from the weapon sight or the unit's own zoom |
| [camera_director_and_spectator.cpp](camera_director_and_spectator.cpp) [.h](../../include/cameras/camera_director_and_spectator.h) | Aims the spectator camera at a player or scenery and runs the unused director |
| [camera_free_and_orbit.cpp](camera_free_and_orbit.cpp) [.h](../../include/cameras/camera_free_and_orbit.h) | Flies the camera freely, follows an object or circles the player's viewpoint |
| [object_camera.cpp](object_camera.cpp) [.h](../../include/cameras/object_camera.h) | Places a scripted camera at an object marker and sets its field of view |
| [camera_lifecycle.cpp](camera_lifecycle.cpp) [.h](../../include/cameras/camera_lifecycle.h) | Reserves scripted camera state and resets local cameras when leaving a map |
| [view_limits.cpp](view_limits.cpp) [.h](../../include/cameras/view_limits.h) | Sets the default field of view, its limits and the greatest camera distance at startup |

### Moving the view and finding visible areas

| File | What it holds |
| --- | --- |
| [camera_observer_motion.cpp](camera_observer_motion.cpp) [.h](../../include/cameras/camera_observer_motion.h) | Blends camera views, avoids walls and finds the areas (clusters) seen through openings (portals) |
| [camera_observer_initialize.cpp](camera_observer_initialize.cpp) [.h](../../include/cameras/camera_observer_initialize.h) | Reserves space for the loaded structure index and each local camera's cluster |
| [camera_observer_view.cpp](camera_observer_view.cpp) [.h](../../include/cameras/camera_observer_view.h) | Returns a local player's current view while a level structure is loaded |

### First-person arms and weapons

| File | What it holds |
| --- | --- |
| [first_person_users.cpp](first_person_users.cpp) [.h](../../include/cameras/first_person_users.h) | Animates each player's arms and weapons with recoil, sway and timed sounds |
| [first_person_user_unit.cpp](first_person_user_unit.cpp) [.h](../../include/cameras/first_person_user_unit.h) | Rebuilds both weapon slots and clears turn history when the viewed unit changes |
| [first_person_weapon_slot.cpp](first_person_weapon_slot.cpp) [.h](../../include/cameras/first_person_weapon_slot.h) | Searches both hands for a weapon or an empty slot, including hidden weapons |
| [first_person_weapon_lookup.cpp](first_person_weapon_lookup.cpp) [.h](../../include/cameras/first_person_weapon_lookup.h) | Finds the last local user who holds a weapon, and the places of the weapon's parts |
| [first_person_memory.cpp](first_person_memory.cpp) [.h](../../include/cameras/first_person_memory.h) | Reserves each local player's weapon records and two poses per hand for blending |
| [first_person_limits.h](../../include/cameras/first_person_limits.h) | Lets a model bone follow its parent if the 64-bone limit left it out of the animation (PC version only) |

### Records and declarations

| File | What it holds |
| --- | --- |
| [camera_command.h](../../include/cameras/camera_command.h) | Camera input and view commands for position, orientation, field of view and blending |
| [camera_damage_settings.h](../../include/cameras/camera_damage_settings.h) | Settings for the kick and shake of the view after a hit |
| [first_person_storage.h](../../include/cameras/first_person_storage.h) | Local records for both weapon slots, animation, recoil, sway and camera adjustments |
| [first_person_render_models.h](../../include/cameras/first_person_render_models.h) | First-person models and the position and orientation of each model part |
