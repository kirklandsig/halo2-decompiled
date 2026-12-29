/* The host owns the process. One game at a time, with a fresh image on
   each start. Serialize start, pause, resume and stop. Always stop before
   closing the library, even when the game ended on its own. */
#ifndef PORT_APP_H
#define PORT_APP_H

#include <stddef.h>
#include <stdint.h>

enum { PORT_LAST_BYTES = 28672 };

struct port_setting_pair
{
	const char *name, *value;
};

enum port_app_state
{
	PORT_IDLE, PORT_STARTING, PORT_RUNNING, PORT_PAUSED, PORT_STOPPING, PORT_ENDED
};

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
struct port_picture_times { uint64_t count, ns; };
struct port_pictures
{
	struct port_picture_times menus, levels;
	uint64_t game, vertex, draw, driver, wait, show, pace;
	/* Of the game's time, what it waited for another thread, by what the
	   file thread had in hand (enum port_file_work in host_waits.h). Then
	   what the game, vertex and drawing parts had no processor for, and
	   the pictures the game made and held back. */
	uint64_t files[6], still, held;
	/* Active time since launch. Zero means no picture yet or no wait. */
	uint64_t first_ns, programs, waiting_since;
};
#endif

/* Elapsed time excludes pauses. Stacks and mappings are live counts
   owned by the game, excluding the image and host thread stacks. */
struct port_progress
{
	enum port_app_state state;
	int result;
	uint64_t frames, nanoseconds;
	unsigned stacks, mappings;
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	struct port_pictures pictures;
	/* 1 while the first player can look around in a level: not in a menu,
	   a pause, a film or a scene that holds the view. */
	int may_look;
#endif
};

#ifdef __cplusplus
extern "C" {
#endif
#pragma GCC visibility push(default)
/* Settings are copied before return. On Android give absolute UTF-8
   paths HALO2_PORT_DRIVE_D (readable folder containing maps, or a disc
   image) and HALO2_PORT_ROOT (private writable folder for saves, cache
   and settings). For an image that is open already, a document of
   Android's, HALO2_PORT_DRIVE_D is "descriptor:N": keep N open until stop
   has returned. HALO2_PORT_CONTENT is the folder of the map packs beside
   an image. HALO2_PORT_XBE passes through verbatim. No content URIs or
   chdir.
   Start returns 0 when accepted, -1 on immediate failure. Poll status
   until PORT_ENDED for the final result (zero for a normal stop,
   2 for a fixed address in use, 125 for a loader or address failure).
   Pause, resume and stop return 0 on success, -1 on failure.
   Pause, resume and stop can wait for a frame or join. Run these on a
   control thread. Stop wakes a paused game. Stop before restarting.
   Status and last are safe throughout. last writes the lines on where
   the sound goes, on each film and on the player's map packs, and then
   the log's tail, with a zero, when size > 0.
   PORT_LAST_BYTES get all of it, and fewer its end. Save it before
   another start. The Android log tag is halo2-port.
   Close asks the game to end as the close of a PC's window does
   (port/window/docs/closing.md): a campaign level that one player plays
   is left first, which saves it at its last checkpoint. That takes some
   seconds, 36 at most while pictures come, and the game is silent
   meanwhile. Anything else ends at the next frame. It wakes a paused game
   and returns at once, 0 when it has asked. Then poll status until
   PORT_STOPPING or PORT_ENDED, and call stop in any case. Leave the
   window attached until then to show the game's own screens. */
int port_start(const struct port_setting_pair *settings, size_t count);
struct port_progress port_status(void);
int port_pause(void);
int port_resume(void);
int port_close(void);
int port_stop(void);
void port_last(char *text, size_t size);
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
struct ANativeWindow;
/* Give the window after start, again when changed and NULL before
   surfaceDestroyed returns. The port takes its own reference. Release
   the caller's reference after the call. Replacement and removal wait
   for all use of the previous window, even while paused. With no window
   the game runs unseen. Pause on background, resume on return. Stop
   also detaches. Finish sending windows and input before stopping.
   Typical order is start, window, pause, window(NULL), window, resume,
   stop. Vulkan and AAudio are automatic. HALO2_PORT_WINDOW=0 disables
   presentation and an empty HALO2_PORT_SOUND_OUTPUT disables sound. */
void port_window(struct ANativeWindow *window);

/* Send whole snapshots, including a first one on connection and NULL
   on removal. Slots 0..3, independent of Android device IDs. Digital
   bits 0..7 are up, down, left, right, start, back, left and right stick
   clicks. Analog bytes 0..255 are A B X Y right bumper left bumper LT RT.
   Use 255 for pressed. Stick axes -32768..32767, right and up positive.
   Leave the sticks' dead zone to the game. touch is 1 for controls on the
   screen, whose drags do not get the longer reach of a gamepad's sticks
   (port/runtime/stick_reach.h). HALO2_PORT_GAMEPAD_SWAP_XY=1
   swaps X and Y in the port. HALO2_PORT_GAMEPADS=0 disables pads. */
struct port_pad_state
{
	uint16_t buttons;
	uint8_t analog[8];
	int16_t left_x, left_y, right_x, right_y;
	uint8_t touch;
};
struct port_motors { uint16_t left, right; };
/* Any thread between start and stop. State is copied. Invalid slots
   are ignored. Poll motors (0..65535, zero when absent or paused).
   Cancel vibration on disconnect, pause and stop. */
void port_pad(unsigned slot, const struct port_pad_state *state);
struct port_motors port_rumble(unsigned slot);
/* Return whether a film is open. A tap during a film presses A for one read. */
int port_film(int tap);
/* Hand on how far the phone was turned since the last call, in radians,
   to the right and down as the player sees the picture. The player's speed
   and directions are applied behind this call. Return 1 while the game takes
   such turns: the settings ask for it (HALO2_PORT_TILT_AIM) and a level is
   being played. With 0 the turn was ignored and the gyroscope can rest. Poll
   with two zeros while it does. Any thread between start and stop. */
int port_tilt(float right, float down);
#endif
#pragma GCC visibility pop
#ifdef __cplusplus
}
#endif
#endif
