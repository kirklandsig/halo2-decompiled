/* Sets up the preferences and states of the four gamepads when the game starts, and clears them when it
   ends. */

#ifndef PLAYER_INPUT_LIFECYCLE_H
#define PLAYER_INPUT_LIFECYCLE_H

/* Clears gamepad preferences, button states and connection flags. Only the PC version also clears the
   start time of the grace period for gamepad changes. */
void player_input_clear_all(void);

/* Sets the four gamepads to their defaults and records which are connected. The grace period keeps a
   gamepad change from immediately ending a movie. */
void input_gamepad_state_initialize(void);

#endif
