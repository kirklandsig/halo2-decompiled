/* Test port/macos/host/gamepad_mac.c through the game's XInput calls in port/runtime/input.c.
   Start at main() for the checks in order. They use SDL's virtual joystick and need no window, sound or real pad.
   The virtual test ignores a DualSense. real_pad() reads a connected pad and tries its motors.

       sh port/macos/test/gamepad.sh            the test
       sh port/macos/test/gamepad.sh real       the real pad: its name and idle state, then one 0.3 s rumble */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "runtime.h"

/* input.c's calls, under the names it gives them */
PORT_EXPORT(XInitDevices, "_XInitDevices@8");
PORT_EXPORT(XGetDeviceChanges, "_XGetDeviceChanges@12");
PORT_EXPORT(XInputOpen, "_XInputOpen@16");
PORT_EXPORT(XInputClose, "_XInputClose@4");
PORT_EXPORT(XInputGetCapabilities, "_XInputGetCapabilities@8");
PORT_EXPORT(XInputGetState, "_XInputGetState@8");
PORT_EXPORT(XInputSetState, "_XInputSetState@8");

/* what input.c asks of the rest of the runtime */
HANDLE port_handle_new(enum port_handle_kind kind, void *object, void (*close)(void *object)) { (void)kind, (void)close; return object; }
void *port_handle_object(HANDLE handle, enum port_handle_kind kind) { (void)kind; return handle; }
BOOL port_handle_close_kind(HANDLE handle, enum port_handle_kind kind) { (void)handle, (void)kind; return TRUE; }
int port_video_fifty(void) { return 0; }
void port_set_error(DWORD error) { (void)error; }
int port_gamepad_script_start(void) { return 0; }
unsigned port_gamepad_script_ports(void) { return 0; }
/* and gamepad_mac.c's wait for a save at a signal */
void port_files_finish(void) {}

static int failures;
static void expect(int ok, const char *what)
{
    if (!ok) {
        ++failures;
        printf("FAIL: %s\n", what);
    }
}

static unsigned short rumble_left, rumble_right;
static int SDLCALL rumble(void *data, Uint16 low, Uint16 high)
{
    (void)data;
    rumble_left = low, rumble_right = high;
    return 1; /* sdl2-compat hands this to SDL 3 as its yes or no: 0 there is a failure, and SDL then forgets the speeds */
}

static DWORD inserted, removed;

/* Collect insertions and removals over enough frames for the backend to search for pads. */
static void frames(void)
{
    DWORD in, out;
    inserted = removed = 0;
    for (int i = 0; i < 40; ++i) {
        port_XGetDeviceChanges(&port_xdevice_gamepad, &in, &out);
        inserted |= in, removed |= out;
        usleep(17000);
    }
}

static struct port_input_gamepad read_pad(HANDLE device)
{
    XINPUT_STATE state;
    memset(&state, 0, sizeof(state));
    expect(port_XInputGetState(device, &state) == ERROR_SUCCESS, "XInputGetState succeeds");
    return state.Gamepad;
}

static int real_pad(void)
{
    port_XInitDevices(0, NULL);
    frames();
    printf("insertions %x\n", (unsigned)inserted);
    if (!inserted)
        return 1;
    HANDLE device = port_XInputOpen(&port_xdevice_gamepad, 0, 0, NULL);
    for (int i = 0; i < 5; ++i) {
        struct port_input_gamepad pad = read_pad(device);
        printf("idle: buttons %02x analog", pad.wButtons);
        for (int j = 0; j < 8; ++j)
            printf(" %d", pad.bAnalogButtons[j]);
        printf(" sticks %d %d / %d %d\n", pad.sThumbLX, pad.sThumbLY, pad.sThumbRX, pad.sThumbRY);
        usleep(200000);
    }
    XINPUT_FEEDBACK feedback;
    DWORD in, out;
    memset(&feedback, 0, sizeof(feedback));
    feedback.Rumble.wLeftMotorSpeed = feedback.Rumble.wRightMotorSpeed = 20000;
    port_XInputSetState(device, &feedback);
    port_XGetDeviceChanges(&port_xdevice_gamepad, &in, &out);
    printf("rumble on for 0.3 s: %s\n", SDL_GetError()[0] ? SDL_GetError() : "no SDL error");
    usleep(300000);
    feedback.Rumble.wLeftMotorSpeed = feedback.Rumble.wRightMotorSpeed = 0;
    port_XInputSetState(device, &feedback);
    port_XGetDeviceChanges(&port_xdevice_gamepad, &in, &out);
    usleep(100000);
    port_XGetDeviceChanges(&port_xdevice_gamepad, &in, &out);
    printf("rumble off\n");
    return failures != 0;
}

static int virtual_index(void)
{
    for (int i = 0; i < SDL_NumJoysticks(); ++i)
        if (SDL_JoystickIsVirtual(i))
            return i;
    return -1;
}

static SDL_Joystick *attach(void)
{
    SDL_VirtualJoystickDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    desc.name = "virtual test pad";
    desc.Rumble = rumble;
    expect(SDL_JoystickAttachVirtualEx(&desc) >= 0, "virtual pad attaches");
    SDL_Joystick *joystick = SDL_JoystickOpen(virtual_index());
    expect(joystick != NULL, "virtual pad opens");
    /* a trigger's axis in the middle is half pulled */
    SDL_JoystickSetVirtualAxis(joystick, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    SDL_JoystickSetVirtualAxis(joystick, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
    return joystick;
}

/* Check for unexpected insertions while the backend starts up. */
static void check_startup_finds_no_pad(void)
{
    port_XInitDevices(0, NULL);
    frames();
    expect(inserted == 0, "no pad at the start");
}

/* Plug in a pad after the first scan and check which port reports it. */
static SDL_Joystick *check_new_pad_appears_on_port_one(void)
{
    SDL_Joystick *joystick = attach();
    frames();
    expect(inserted == 1, "a pad plugged in later shows in port 1");
    return joystick;
}

/* Open the pad through XInput and return its handle for the remaining checks. */
static HANDLE check_port_one_opens(void)
{
    HANDLE device = port_XInputOpen(&port_xdevice_gamepad, 0, 0, NULL);
    expect(device != NULL, "XInputOpen");
    return device;
}

/* Check that XInput identifies the device as a gamepad. */
static void check_device_reports_gamepad_subtype(HANDLE device)
{
    XINPUT_CAPABILITIES capabilities;
    expect(port_XInputGetCapabilities(device, &capabilities) == ERROR_SUCCESS &&
           capabilities.SubType == XINPUT_DEVSUBTYPE_GC_GAMEPAD, "capabilities");
}

/* Check every button and stick before moving any control. */
static void check_idle_pad_reads_zero(HANDLE device)
{
    struct port_input_gamepad pad = read_pad(device);
    int quiet = !pad.wButtons && !pad.sThumbLX && !pad.sThumbLY && !pad.sThumbRX && !pad.sThumbRY;
    for (int i = 0; i < 8; ++i)
        quiet &= !pad.bAnalogButtons[i];
    expect(quiet, "idle pad reads as nothing held");
}

/* Check the digital bits and analog values on both press and release of each button. */
static void check_buttons_map_to_game_controls(SDL_Joystick *joystick, HANDLE device)
{
    static const struct { int button, digital, analog; const char *name; } map[] = {
        {SDL_CONTROLLER_BUTTON_A, 0, 0, "a"},
        {SDL_CONTROLLER_BUTTON_B, 0, 1, "b"},
        {SDL_CONTROLLER_BUTTON_X, 0, 2, "x"},
        {SDL_CONTROLLER_BUTTON_Y, 0, 3, "y"},
        {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 0, 4, "right bumper: black"},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0, 5, "left bumper: white"},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, 0x01, -1, "up"},
        {SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0x02, -1, "down"},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0x04, -1, "left"},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0x08, -1, "right"},
        {SDL_CONTROLLER_BUTTON_START, 0x10, -1, "start"},
        {SDL_CONTROLLER_BUTTON_BACK, 0x20, -1, "back"},
        {SDL_CONTROLLER_BUTTON_LEFTSTICK, 0x40, -1, "left stick"},
        {SDL_CONTROLLER_BUTTON_RIGHTSTICK, 0x80, -1, "right stick"},
        {SDL_CONTROLLER_BUTTON_GUIDE, 0, -1, "guide: nothing"},
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        for (int down = 1; down >= 0; --down) {
            SDL_JoystickSetVirtualButton(joystick, map[i].button, (Uint8)down);
            struct port_input_gamepad pad = read_pad(device);
            int ok = pad.wButtons == (down ? map[i].digital : 0);
            for (int j = 0; j < 8; ++j)
                ok &= pad.bAnalogButtons[j] == (down && j == map[i].analog ? 255 : 0);
            expect(ok, map[i].name);
        }
    }
}

/* Check each trigger at full pull, halfway and at rest while the other stays released. */
static void check_triggers_scale_independently(SDL_Joystick *joystick, HANDLE device)
{
    for (int side = 0; side < 2; ++side) {
        static const struct { int raw, value; } trigger[] = {{32767, 255}, {0, 127}, {-32768, 0}};
        for (size_t i = 0; i < sizeof(trigger) / sizeof(trigger[0]); ++i) {
            SDL_JoystickSetVirtualAxis(joystick, SDL_CONTROLLER_AXIS_TRIGGERLEFT + side, (Sint16)trigger[i].raw);
            struct port_input_gamepad pad = read_pad(device);
            expect(pad.bAnalogButtons[6 + side] == trigger[i].value && !pad.bAnalogButtons[7 - side], "trigger");
            printf("trigger %d: axis %d reads %d\n", side, trigger[i].raw, pad.bAnalogButtons[6 + side]);
        }
    }
}

/* Check each stick axis in isolation, including the limit when negating -32768. */
static void check_only_vertical_stick_axes_are_inverted(SDL_Joystick *joystick, HANDLE device)
{
    for (int axis = 0; axis < 4; ++axis) {
        static const int raw[] = {32767, -32768, 0};
        for (size_t i = 0; i < sizeof(raw) / sizeof(raw[0]); ++i) {
            SDL_JoystickSetVirtualAxis(joystick, axis, (Sint16)raw[i]);
            struct port_input_gamepad pad = read_pad(device);
            const short got[4] = {pad.sThumbLX, pad.sThumbLY, pad.sThumbRX, pad.sThumbRY};
            int want = !(axis & 1) ? raw[i] : raw[i] == -32768 ? 32767 : -raw[i];
            for (int j = 0; j < 4; ++j)
                expect(got[j] == (j == axis ? want : 0), "stick");
            printf("stick axis %d: %d reads %d\n", axis, raw[i], got[axis]);
        }
    }
}

/* Request different speeds so the callback can tell the two motors apart. */
static void check_left_speed_drives_low_motor(HANDLE device)
{
    XINPUT_FEEDBACK feedback;
    memset(&feedback, 0, sizeof(feedback));
    feedback.Rumble.wLeftMotorSpeed = 30000;
    feedback.Rumble.wRightMotorSpeed = 10000;
    port_XInputSetState(device, &feedback);
    frames();
    expect(rumble_left == 30000 && rumble_right == 10000, "rumble: left is the low motor");
}

/* Check the last speed reported after one SDL rumble interval. SDL may suppress repeats. */
static void check_long_rumble_continues(void)
{
    frames();
    frames();
    expect(rumble_left == 30000, "a long rumble goes on");
}

/* Check that both motors stop before the next frame when the player leaves. */
static void check_going_away_stops_motors(void)
{
    port_gamepad_away(1);
    expect(!rumble_left && !rumble_right, "away: the motors stop at once");
}

/* Check that the earlier rumble request takes effect again when the player returns. */
static void check_returning_resumes_rumble(void)
{
    port_gamepad_away(0);
    frames();
    expect(rumble_left == 30000, "back: the motors run again");
}

/* Check that the game's exit call silences both motors. */
static void check_exit_stops_motors(void)
{
    port_gamepad_stop_rumble();
    expect(!rumble_left && !rumble_right, "stop at exit");
}

/* Disconnect the virtual pad and check the removal bit for port one. */
static void check_unplugging_reports_removal(SDL_Joystick *joystick)
{
    SDL_JoystickClose(joystick);
    SDL_JoystickDetachVirtual(virtual_index());
    frames();
    expect(removed == 1, "unplugging shows as a removal");
}

/* Check that the old handle no longer supplies input before closing it. */
static void check_unplugged_pad_has_no_state(HANDLE device)
{
    XINPUT_STATE state;
    expect(port_XInputGetState(device, &state) != ERROR_SUCCESS, "no state from an unplugged pad");
    port_XInputClose(device);
}

/* Check that the same model gets its old port when plugged in again. */
static void check_reconnected_pad_returns_to_port_one(void)
{
    attach();
    frames();
    expect(inserted == 1, "plugged in again: port 1 again");
}

/* Check that quitting SDL removes the pad, as when the window fails to start. */
static void check_sdl_quit_removes_pad(void)
{
    SDL_Quit();
    frames();
    expect(removed & 1, "the library ended: the pad is taken out");
}

/* Check that the backend finds a new pad after restarting SDL. */
static void check_sdl_restart_finds_pad(void)
{
    attach();
    frames();
    expect(inserted & 1, "and the library starts again");
}

/* Run the virtual pad checks unless the caller asks to try a real pad. */
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "real"))
        return real_pad();
    setenv("SDL_GAMECONTROLLER_IGNORE_DEVICES", "0x054c/0x0ce6", 1);

    check_startup_finds_no_pad();
    SDL_Joystick *joystick = check_new_pad_appears_on_port_one();
    HANDLE device = check_port_one_opens();
    check_device_reports_gamepad_subtype(device);

    check_idle_pad_reads_zero(device);
    check_buttons_map_to_game_controls(joystick, device);
    check_triggers_scale_independently(joystick, device);
    check_only_vertical_stick_axes_are_inverted(joystick, device);

    check_left_speed_drives_low_motor(device);
    check_long_rumble_continues();
    check_going_away_stops_motors();
    check_returning_resumes_rumble();
    check_exit_stops_motors();

    check_unplugging_reports_removal(joystick);
    check_unplugged_pad_has_no_state(device);
    check_reconnected_pad_returns_to_port_one();
    check_sdl_quit_removes_pad();
    check_sdl_restart_finds_pad();

    printf("%s\n", failures ? "FAILED" : "passed");
    return failures != 0;
}
