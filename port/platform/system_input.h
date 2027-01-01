/* port: the input devices of the console's system services (gamepads and
   their rumble, device insertion and removal), as the game uses them.
   The port reports device changes only for gamepads.
   Part of the platform layer's xtl.h; port/runtime has the calls.

   Field offsets and values were read from the game's own compiled code:
   input_open_devices (device table), input_update_device_changes (open,
   capabilities and their sub-types), input_read_gamepads (gamepad state) and
   input_send_rumble (rumble feedback, 0x46 bytes each). */
#ifndef PORT_SYSTEM_INPUT_H
#define PORT_SYSTEM_INPUT_H

#include "system_types.h"

/* a device type is the address of a description the system owns: the
   game's build pushes data addresses for the gamepad, memory unit and voice
   device types */
struct port_xdevice_type;
#ifdef __cplusplus
extern "C" {
#endif
extern struct port_xdevice_type port_xdevice_gamepad;
extern struct port_xdevice_type port_xdevice_memory_unit;
extern struct port_xdevice_type port_xdevice_voice_microphone;
extern struct port_xdevice_type port_xdevice_voice_headphone;
#ifdef __cplusplus
}
#endif
#define XDEVICE_TYPE_GAMEPAD (&port_xdevice_gamepad)
#define XDEVICE_TYPE_MEMORY_UNIT (&port_xdevice_memory_unit)
#define XDEVICE_TYPE_VOICE_MICROPHONE (&port_xdevice_voice_microphone)
#define XDEVICE_TYPE_VOICE_HEADPHONE (&port_xdevice_voice_headphone)

#define XDEVICE_NO_SLOT 0

/* one row of the device table the game sets up at startup: a type and how
   many of it to prepare for (8 bytes) */
typedef struct port_device_prealloc
{
	PORT_ADDRESS(struct port_xdevice_type *) port_type;
	DWORD port_count;
} XDEVICE_PREALLOC_TYPE;

/* A gamepad's sub-type, the byte at +0 of its capabilities: the big gamepad,
   or the slim one (_ALT). It selects pictures and settings panes. */
#define XINPUT_DEVSUBTYPE_GC_GAMEPAD 0x01
#define XINPUT_DEVSUBTYPE_GC_GAMEPAD_ALT 0x02

typedef struct port_input_capabilities
{
	BYTE SubType;
} XINPUT_CAPABILITIES;

/* a gamepad's buttons and sticks: the button bits at +0, eight analog
   buttons at +2, the four stick axes at +0xa.
   Bits 0 to 7 are up, down, left, right, start, back, left stick and right
   stick. The analog buttons are A, B, X, Y, black, white, left trigger and
   right trigger. port/runtime/runtime.h has names for both. */
struct port_input_gamepad
{
	WORD wButtons;
	BYTE bAnalogButtons[8];
	short sThumbLX;
	short sThumbLY;
	short sThumbRX;
	short sThumbRY;
};

/* a gamepad's state: the gamepad at +4 */
typedef struct port_input_state
{
	DWORD port_change_count;    /* The port counts state updates here, even identical ones. The game ignores this word. */
	struct port_input_gamepad Gamepad;
} XINPUT_STATE;

/* a rumble request: its status first, the two motor speeds at +0x42
   and +0x44. The game checks for ERROR_IO_PENDING. The port completes
   valid requests at once. Packed to 0x46 bytes */
#pragma pack(push, 1)
struct port_input_feedback_header
{
	DWORD dwStatus;
	BYTE port_unused04[0x3e];
};

struct port_input_rumble
{
	WORD wLeftMotorSpeed;
	WORD wRightMotorSpeed;
};

typedef struct port_input_feedback
{
	struct port_input_feedback_header Header;
	struct port_input_rumble Rumble;
} XINPUT_FEEDBACK;
#pragma pack(pop)

#ifdef __cplusplus
extern "C" {
#endif

/* XGetDeviceChanges returns TRUE if devices came or went since the last
   call. Each of the two masks has one bit per controller port.
   XInputOpen returns NULL on failure. XInputGetCapabilities returns
   ERROR_SUCCESS or an error code. The game tests XInputGetState with
   SUCCEEDED, so a failure there must have the top bit set. */
void WINAPI XInitDevices(DWORD count, XDEVICE_PREALLOC_TYPE *types);
BOOL WINAPI XGetDeviceChanges(struct port_xdevice_type *type, DWORD *insertions, DWORD *removals);
HANDLE WINAPI XInputOpen(struct port_xdevice_type *type, DWORD port, DWORD slot, void *parameters);
void WINAPI XInputClose(HANDLE device);
DWORD WINAPI XInputGetCapabilities(HANDLE device, XINPUT_CAPABILITIES *capabilities);
DWORD WINAPI XInputGetState(HANDLE device, XINPUT_STATE *state);
void WINAPI XInputSetState(HANDLE device, XINPUT_FEEDBACK *feedback);

#ifdef __cplusplus
}
#endif

#endif
