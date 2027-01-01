# What the player sees over the picture

The heads-up display (HUD) lies over each local player's view during play. It shows shields, ammunition, a motion sensor, markers over
players and goals, messages, control hints and, in a match, the scoreboard. Its images and texts are widgets, small pieces that the map
file groups into layouts: one for a weapon, one for the player's unit, one for its seat, one for the score. The code here decides which
widgets appear, fills in the numbers and draws them.

## How it works

1. **Each tick**, a step of the game's clock, [`hud_tick_all_players`](hud.cpp) runs after the world has moved.
   [`motion_sensor_sample_players`](radar_blips.cpp) checks nearby player units each tick and searches for other objects about
   every half second. [`new_hud_update`](new_hud_state_and_layouts.cpp) updates the shield reading, ammunition warnings and
   warning sounds. With messages on, [`hud_messages_update`](hud_message_display.cpp) ages the prompt and checks for expired messages.
   It skips this work during cutscenes and for players with a fully open scoreboard.
2. **For each local view**, [`hud_draw_for_current_player`](hud_prompts_and_item_messages.cpp) draws after the scene.
   For the [object in reach](../../players/player_interaction.cpp), [`hud_update_action_prompt`](hud_prompts_and_item_messages.cpp) chooses a message.
   [`hud_get_message_text`](new_hud_state_and_layouts.cpp) looks up the words. [`hud_draw_player_messages`](hud_message_display.cpp)
   draws them after campaign markers and [scripted waypoints](hud_scripted_waypoints.cpp).
3. **The layouts.** [`new_hud_render_current_view`](new_hud_frame.cpp) takes over.
   [`hud_player_status_build`](hud_player_status.cpp) writes down what there is to show: health, weapons, seat, score and time.
   [`new_hud_status_is_loaded`](new_hud_state_and_layouts.cpp) asks for the images and letters that this needs. If all are in
   memory, [`new_hud_status_draw`](new_hud_state_and_layouts.cpp) draws the widgets whose conditions hold. If not, it draws the last
   complete status again.
4. **Over the widgets.** The motion sensor comes next if the rules allow it and the player is not zoomed in.
   Then come the game type's markers, the warning icons and the hint panel.
   [`game_engine_render_overlay`](../../game_rules/game_engine_shared_rules.cpp) comes last with players' names, the fade to black
   and the scoreboard ([`game_engine_scoreboard_draw`](game_engine_scoreboard.cpp)). Once the scoreboard is fully open,
   the game skips the widgets, motion sensor, markers, warnings and hint panel for that player.

A marker belongs to a point in the world. [`hud_marker_draw`](hud_marker_projection.cpp) finds the point on the screen. If the target is
out of view, the marker moves to an ellipse around the center of the view. Only a marker with `never_fades` set shows a pointer
at the edge. The pointer points outward.

Control hints teach the buttons. [`player_hint_update`](player_hints.cpp) picks a hint whose conditions hold and drops it when the
player has done what the hint asks. The two hardest campaign difficulties disable control hints. Progress is kept with the player's profile.
[`player_hint_draw`](player_hint_drawing.cpp) gives a betrayal prompt first place on the panel, then a scripted message, then the control hint.

## Where to start

- [new_hud_frame.cpp](new_hud_frame.cpp) shows in one function what is drawn after the prompts, markers and messages, and in which order.
- [new_hud_state_and_layouts.cpp](new_hud_state_and_layouts.cpp) looks up HUD strings and supplies layouts, conditions, warnings and widget values.
- [radar_blips.cpp](radar_blips.cpp) shows who appears on the motion sensor.
- [player_hud_markers.cpp](player_hud_markers.cpp) shows the marker over a player and at the place of a death.
- [player_hint_conditions.cpp](player_hint_conditions.cpp) shows when each hint appears and what it waits for. Two of the 32 slots are unused.
- [hud_message_display.cpp](hud_message_display.cpp) shows how queued messages are drawn.
- The words and letters come from [text](../text/README.md), the scores from [game_rules](../../game_rules/README.md) and the way to the screen from [rendering](../../rendering/README.md). A note tells how a [screen rectangle](../../../docs/notes/screen_quads.md) is drawn.

## The files

### State, messages and prompts

| File | What it holds |
| --- | --- |
| [interface.cpp](interface.cpp) [.h](../../../include/menus_and_screens/hud/interface.h) | Sets up the HUD, first-person weapons and objectives and looks up shared assets |
| [hud.cpp](hud.cpp) [.h](../../../include/menus_and_screens/hud/hud.h) | Initializes HUD settings and updates messages, waypoints and motion sensor readings |
| [hud_state_allocation.cpp](hud_state_allocation.cpp) [.h](../../../include/menus_and_screens/hud/hud_state_allocation.h) | Reserves game state memory for local HUD messages, prompts and the shared countdown |
| [hud_message_display.cpp](hud_message_display.cpp) [.h](../../../include/menus_and_screens/hud/hud_message_display.h) | Queues and draws messages and prompts. Keeps the tutorial text and the countdown but draws neither |
| [hud_messages_after_load.cpp](hud_messages_after_load.cpp) [.h](../../../include/menus_and_screens/hud/hud_messages_after_load.h) | Clears queued HUD messages after loading while preserving prompts and the countdown |
| [hud_prompts_and_item_messages.cpp](hud_prompts_and_item_messages.cpp) [.h](../../../include/menus_and_screens/hud/hud_prompts_and_item_messages.h) | Selects action prompts, reports pickups and draws teammate markers and messages |

### Layouts and their widgets

| File | What it holds |
| --- | --- |
| [new_hud_frame.cpp](new_hud_frame.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_frame.h) | Draws the player's HUD, motion sensor, game mode display, warnings and hints |
| [new_hud_state_and_layouts.cpp](new_hud_state_and_layouts.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_state_and_layouts.h) | Tests and draws HUD layouts and updates shields, ammunition warnings, sounds and fades |
| [hud_player_status.cpp](hud_player_status.cpp) [.h](../../../include/menus_and_screens/hud/hud_player_status.h) | Gathers unit, seat, weapon, score, timer and voice information for the HUD |
| [new_hud_unit_and_seat.cpp](new_hud_unit_and_seat.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_unit_and_seat.h) | Chooses unit and seat HUD layouts, preferring alternate layouts in multiplayer |
| [new_hud_player_style.cpp](new_hud_player_style.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_player_style.h) | Selects the HUD style from the local player's character model |
| [new_hud_widget_layout.cpp](new_hud_widget_layout.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_widget_layout.h) | Formats HUD text, selects fonts and moves, rotates and scales widgets |
| [new_hud_anchors.cpp](new_hud_anchors.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_anchors.h) | Places widgets relative to view corners, the center or a weapon's tracked target |
| [user_interface_hud_functions.cpp](user_interface_hud_functions.cpp) [.h](../../../include/menus_and_screens/hud/user_interface_hud_functions.h) | Looks up HUD drawing values, style and player emblem settings for each view |
| [new_hud_bitmap_loading.cpp](new_hud_bitmap_loading.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_bitmap_loading.h) | Requests the selected HUD texture and reports whether loading is complete |
| [new_hud_bitmap_drawing.cpp](new_hud_bitmap_drawing.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_bitmap_drawing.h) | Places and colors HUD images for shields, scores and zone indicators |
| [new_hud_overlay_loading.cpp](new_hud_overlay_loading.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_overlay_loading.h) | Requests the overlay texture for the current layout and player style |
| [new_hud_overlay_drawing.cpp](new_hud_overlay_drawing.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_overlay_drawing.h) | Draws full-screen HUD effects centered on their chosen anchors |
| [new_hud_text_drawing.cpp](new_hud_text_drawing.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_text_drawing.h) | Positions and draws HUD numbers, player names and messages |
| [interface_bitmap_quad.cpp](interface_bitmap_quad.cpp) [.h](../../../include/menus_and_screens/hud/interface_bitmap_quad.h) | Draws a selected bitmap region across the four corners of a HUD widget |
| [interface_quads.cpp](interface_quads.cpp) [.h](../../../include/menus_and_screens/hud/interface_quads.h) | Draws split-screen dividers, and places, scales and rotates bitmaps |

### Warnings and control hints

| File | What it holds |
| --- | --- |
| [new_hud_warning_icons.cpp](new_hud_warning_icons.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_warning_icons.h) | Draws flashing and fading warning icons below the center of the view |
| [new_hud_warning_pulses.cpp](new_hud_warning_pulses.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_warning_pulses.h) | Synchronizes flashing HUD warnings and plays their sounds when they begin |
| [new_hud_bitmap_and_sound.cpp](new_hud_bitmap_and_sound.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_bitmap_and_sound.h) | Selects images and starts or stops warning sounds for the player's HUD style |
| [player_hints.cpp](player_hints.cpp) [.h](../../../include/menus_and_screens/hud/player_hints.h) | Records what players do, picks the control hint to show and saves progress with the profile |
| [player_hint_conditions.cpp](player_hint_conditions.cpp) [.h](../../../include/menus_and_screens/hud/player_hint_conditions.h) | Checks when to show each control hint and whether the player followed it |
| [player_hint_state.cpp](player_hint_state.cpp) [.h](../../../include/menus_and_screens/hud/player_hint_state.h) | Prepares control hints for each map and saves progress when players leave it |
| [player_hint_drawing.cpp](player_hint_drawing.cpp) [.h](../../../include/menus_and_screens/hud/player_hint_drawing.h) | Draws a hint, scripted message or betrayal prompt on its panel in the middle of the view |

### Motion sensor, waypoints and markers

| File | What it holds |
| --- | --- |
| [radar_blips.cpp](radar_blips.cpp) [.h](../../../include/menus_and_screens/hud/radar_blips.h) | Tracks nearby units and creatures, fades old blips and checks for threats |
| [radar_blip_rendering.cpp](radar_blip_rendering.cpp) [.h](../../../include/menus_and_screens/hud/radar_blip_rendering.h) | Draws motion sensor blips and overlays the pulse and mask on the HUD |
| [hud_scripted_waypoints.cpp](hud_scripted_waypoints.cpp) [.h](../../../include/menus_and_screens/hud/hud_scripted_waypoints.h) | Tracks and draws scripted waypoints for individual players and teams |
| [hud_nav_point_visibility.cpp](hud_nav_point_visibility.cpp) [.h](../../../include/menus_and_screens/hud/hud_nav_point_visibility.h) | Tests whether anything blocks the view from a player's head to a waypoint |
| [game_engine_teammate_markers.cpp](game_engine_teammate_markers.cpp) | Marks teammates in Slayer while the viewer has a unit |
| [player_hud_markers.cpp](player_hud_markers.cpp) [.h](../../../include/menus_and_screens/hud/player_hud_markers.h) | Marks players and death sites and shows speech, activity and respawn progress |
| [player_marker_activity.cpp](player_marker_activity.cpp) [.h](../../../include/menus_and_screens/hud/player_marker_activity.h) | Times what a player's marker reports, such as firing or a hit, and the fading name of a target |
| [player_marker_color.cpp](player_marker_color.cpp) | Chooses the marker color for the local player's HUD style |
| [hud_marker_projection.cpp](hud_marker_projection.cpp) | Places markers over targets and projects offscreen pointers onto an ellipse |
| [hud_marker_occlusion_check.cpp](hud_marker_occlusion_check.cpp) [.h](../../../include/menus_and_screens/hud/hud_marker_occlusion_check.h) | Checks whether any marker icon changes when its target is hidden |
| [hud_marker_pointer.cpp](hud_marker_pointer.cpp) [.h](../../../include/menus_and_screens/hud/hud_marker_pointer.h) | Points down at onscreen targets or outward toward offscreen targets |
| [hud_marker_icons.cpp](hud_marker_icons.cpp) [.h](../../../include/menus_and_screens/hud/hud_marker_icons.h) | Draws player and objective icons above targets or at the screen edge |
| [hud_marker_border.cpp](hud_marker_border.cpp) [.h](../../../include/menus_and_screens/hud/hud_marker_border.h) | Draws a border around onscreen marker icons with a gap for the pointer |

### Scoreboard and standings

| File | What it holds |
| --- | --- |
| [game_engine_scoreboard.cpp](game_engine_scoreboard.cpp) [.h](../../../include/menus_and_screens/hud/game_engine_scoreboard.h) | Lays out and draws the scoreboard and tells whether it hides the rest of the display |
| [scoreboard_cells.cpp](scoreboard_cells.cpp) [.h](../../../include/menus_and_screens/hud/scoreboard_cells.h) | Sets up scoreboard cells and draws player icons and the bars for connection quality |
| [new_hud_player_icon.cpp](new_hud_player_icon.cpp) [.h](../../../include/menus_and_screens/hud/new_hud_player_icon.h) | Draws score row icons with each player's colors and the chosen opacity |

### Records and declarations

| File | What it holds |
| --- | --- |
| [hud_status.h](../../../include/menus_and_screens/hud/hud_status.h) | Records for HUD readings, shield fades, ammunition warnings, flashes and sounds |
| [hud_widgets.h](../../../include/menus_and_screens/hud/hud_widgets.h) | HUD layout records for images, text, screen effects and their display conditions |
| [interface_draw_inputs.h](../../../include/menus_and_screens/hud/interface_draw_inputs.h) | Shared HUD shader inputs for markers, colors, bitmaps and each player's opacity |
| [hud_marker.h](../../../include/menus_and_screens/hud/hud_marker.h) | HUD marker records and calls to position and draw player and objective icons |
| [main_messages.h](../../../include/menus_and_screens/hud/main_messages.h) | Messages about saving and changes of level section, and a call that finds the first local player |
