/* port/macos/host/gamepad_mac.c: the host input backend for gamepads on macOS. It asks SDL's GameController calls
   (SDL 2's names; Homebrew's sdl2-compat) which gamepads are plugged in, puts each into a free port of the runtime's
   four (port/runtime/input.c), gives the game their state and runs their motors. It takes gamepad_evdev.c's place:
   port_evdev_start, which XInitDevices calls, starts it.

   The library is loaded at run time (HALO2_PORT_WINDOW_LIBRARY, the window's, when set, so both use one copy), so a Mac
   without it still runs the game, with no gamepads. HALO2_PORT_GAMEPADS=0 turns the backend off,
   HALO2_PORT_GAMEPAD_SWAP_XY=1 swaps X and Y, HALO2_PORT_GAMEPAD_LOG=1 prints each change of the buttons held.
   SDL_GAMECONTROLLERCONFIG and SDL's other settings work as usual (the library reads them).

   The mapping is by place, as in the other backends: cross/A, circle/B, square/X, triangle/Y; the right bumper is the
   black button and the left one the white one; Options is start and Create is back.

   Threads. Only the signal handler has a thread to help it. macOS wants devices looked at on the program's first thread,
   where the game runs. The gamepads are read at each XInputGetState (before_read) and at each XGetDeviceChanges for
   gamepads (port_mac_gamepads_poll), once a frame whether or not a gamepad is in, so one plugged in later is found.
   A press that begins and ends between two reads is lost. Only the motors' stop may come from another thread.

   Shutdown starts at stop_on_signals, even when gamepads are off. For signals that would end the program,
   a helper thread waits for pending saves and tries to stop the motors before it sends the signal again. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../../runtime/host_input.h"

/* the runtime's own (runtime.h): input.c's claim of that port alone, and files.c's wait until a save being written is
   whole, three seconds at most */
int port_gamepad_claim_port(int port);
void port_files_finish(void);
void port_evdev_start(void);
void PORT_HOST_CALL port_mac_gamepads_poll(void);

/* ---- the library's calls and numbers (SDL 2), declared here so that no header of it is needed to build ---- */

typedef struct SDL_GameController SDL_GameController;
#define SDL_INIT_GAMECONTROLLER 0x2000u
#define SDL_FIRST_JOYSTICK_EVENT 0x600u
#define SDL_LAST_JOYSTICK_EVENT 0x6ffu
enum { BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y, BUTTON_BACK, BUTTON_GUIDE, BUTTON_START, BUTTON_LEFTSTICK,
       BUTTON_RIGHTSTICK, BUTTON_LEFTSHOULDER, BUTTON_RIGHTSHOULDER, BUTTON_DPAD_UP, BUTTON_DPAD_DOWN,
       BUTTON_DPAD_LEFT, BUTTON_DPAD_RIGHT };
enum { AXIS_LEFTX, AXIS_LEFTY, AXIS_RIGHTX, AXIS_RIGHTY, AXIS_TRIGGERLEFT, AXIS_TRIGGERRIGHT };

static struct {
    int (*SetHint)(const char *, const char *);
    int (*InitSubSystem)(uint32_t);
    uint32_t (*WasInit)(uint32_t);
    const char *(*GetError)(void);
    int (*NumJoysticks)(void);
    int (*IsGameController)(int);
    int32_t (*JoystickGetDeviceInstanceID)(int);
    SDL_GameController *(*GameControllerOpen)(int);
    void (*GameControllerClose)(SDL_GameController *);
    int (*GameControllerGetAttached)(SDL_GameController *);
    const char *(*GameControllerName)(SDL_GameController *);
    uint16_t (*GameControllerGetVendor)(SDL_GameController *);
    uint16_t (*GameControllerGetProduct)(SDL_GameController *);
    void *(*GameControllerGetJoystick)(SDL_GameController *);
    int32_t (*JoystickInstanceID)(void *);
    void (*GameControllerUpdate)(void);
    uint8_t (*GameControllerGetButton)(SDL_GameController *, int);
    int16_t (*GameControllerGetAxis)(SDL_GameController *, int);
    int (*GameControllerRumble)(SDL_GameController *, uint16_t, uint16_t, uint32_t);
    void (*FlushEvents)(uint32_t, uint32_t);
    void (*Delay)(uint32_t);
} sdl;

/* a motor speed lasts this long in the library unless sent again, so a game that stops polling does not leave a motor
   running; while it runs it is sent again after half of that (milliseconds) */
#define RUMBLE_LASTS 1000
#define RUMBLE_AGAIN 500
#define SCAN_INTERVAL_MS 500
#define RUMBLE_STOP_MS 50
#define STOP_LOCK_ATTEMPTS 20
#define STOP_LOCK_RETRY_US 5000

#define PADS 4
static struct {
    SDL_GameController *controller; /* NULL: no pad here; the index is the backend's port */
    int32_t instance;
    int swap_xy;
    uint16_t left, right; /* the motor speeds last sent */
    uint64_t sent;
    uint32_t shown; /* what HALO2_PORT_GAMEPAD_LOG last printed */
} pads[PADS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int running;

static uint64_t milliseconds(void) { return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000; }

static int setting_is(const char *name, char value)
{
    const char *found = getenv(name);
    return found && found[0] == value;
}

static int load(void)
{
    const char *named = getenv("HALO2_PORT_WINDOW_LIBRARY");
    const char *files[] = {named && *named ? named : NULL, "/opt/homebrew/lib/libSDL2-2.0.0.dylib",
                           "/usr/local/lib/libSDL2-2.0.0.dylib", "libSDL2-2.0.0.dylib"};
    void *library = NULL;
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]) && !library; ++i)
        if (files[i])
            library = dlopen(files[i], RTLD_NOW | RTLD_LOCAL);
    if (!library)
        return 0;
#define CALL(name)                                        \
    if (!(*(void **)&sdl.name = dlsym(library, "SDL_" #name))) \
        return 0
    CALL(SetHint);
    CALL(InitSubSystem);
    CALL(WasInit);
    CALL(GetError);
    CALL(NumJoysticks);
    CALL(IsGameController);
    CALL(JoystickGetDeviceInstanceID);
    CALL(GameControllerOpen);
    CALL(GameControllerClose);
    CALL(GameControllerGetAttached);
    CALL(GameControllerName);
    CALL(GameControllerGetVendor);
    CALL(GameControllerGetProduct);
    CALL(GameControllerGetJoystick);
    CALL(JoystickInstanceID);
    CALL(GameControllerUpdate);
    CALL(GameControllerGetButton);
    CALL(GameControllerGetAxis);
    CALL(GameControllerRumble);
    CALL(FlushEvents);
    CALL(Delay);
#undef CALL
    return 1;
}

static int initialize(void)
{
    /* Ctrl+C stays the program's; the port itself sees to a window without the focus (port_gamepad_away) */
    sdl.SetHint("SDL_NO_SIGNAL_HANDLERS", "1");
    sdl.SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    sdl.SetHint("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE", "1"); /* rumble over Bluetooth too */
    sdl.SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0"); /* by place on every make */
    if (sdl.InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0)
        return 1;
    fprintf(stderr, "port runtime: gamepads: SDL cannot start (%s); no gamepads\n", sdl.GetError());
    return 0;
}

/* Clear the slot and tell the runtime the gamepad is gone. The caller holds the lock. */
static void forget_controller(int port)
{
    memset(&pads[port], 0, sizeof(pads[port]));
    port_gamepad_disconnect(port);
}

/* Close a detached controller. After SDL shuts down, update only forgets the old handles. */
static void take_out(int port)
{
    sdl.GameControllerClose(pads[port].controller);
    forget_controller(port);
    fprintf(stderr, "port runtime: gamepads: gamepad %d is gone\n", port + 1);
}

static void publish(int port)
{
    static const int digital[8] = {BUTTON_DPAD_UP, BUTTON_DPAD_DOWN, BUTTON_DPAD_LEFT, BUTTON_DPAD_RIGHT,
                                   BUTTON_START, BUTTON_BACK, BUTTON_LEFTSTICK, BUTTON_RIGHTSTICK};
    SDL_GameController *c = pads[port].controller;
    unsigned short buttons = 0;
    unsigned char analog[8];
    short stick[4];
    if (!c)
        return;
    if (!sdl.GameControllerGetAttached(c)) {
        take_out(port);
        return;
    }
    for (int i = 0; i < 8; ++i)
        if (sdl.GameControllerGetButton(c, digital[i]))
            buttons |= (unsigned short)(1u << i);
    analog[0] = sdl.GameControllerGetButton(c, BUTTON_A) ? 255 : 0;
    analog[1] = sdl.GameControllerGetButton(c, BUTTON_B) ? 255 : 0;
    analog[2] = sdl.GameControllerGetButton(c, pads[port].swap_xy ? BUTTON_Y : BUTTON_X) ? 255 : 0;
    analog[3] = sdl.GameControllerGetButton(c, pads[port].swap_xy ? BUTTON_X : BUTTON_Y) ? 255 : 0;
    analog[4] = sdl.GameControllerGetButton(c, BUTTON_RIGHTSHOULDER) ? 255 : 0; /* black */
    analog[5] = sdl.GameControllerGetButton(c, BUTTON_LEFTSHOULDER) ? 255 : 0;  /* white */
    for (int i = 0; i < 2; ++i) {
        int value = sdl.GameControllerGetAxis(c, AXIS_TRIGGERLEFT + i);
        analog[6 + i] = (unsigned char)(value <= 0 ? 0 : value * 255 / 32767);
    }
    /* the library's y grows downwards, the game's upwards */
    for (int i = 0; i < 4; ++i) {
        int value = sdl.GameControllerGetAxis(c, AXIS_LEFTX + i);
        if (i & 1)
            value = value == -32768 ? 32767 : -value;
        stick[i] = (short)value;
    }
    port_gamepad_set_state(port, buttons, analog, stick[0], stick[1], stick[2], stick[3]);
    if (setting_is("HALO2_PORT_GAMEPAD_LOG", '1')) {
        /* Compare one bit per control so small changes in pressure or angle stay out of the log. */
        enum { ANALOG_THRESHOLD = 64, STICK_THRESHOLD = 16384, FIRST_ANALOG_BIT = 16, FIRST_STICK_BIT = 24 };
        uint32_t now = buttons;
        for (int i = 0; i < 8; ++i)
            now |= (uint32_t)(analog[i] > ANALOG_THRESHOLD) << (FIRST_ANALOG_BIT + i);
        for (int i = 0; i < 4; ++i)
            now |= (uint32_t)(abs(stick[i]) > STICK_THRESHOLD) << (FIRST_STICK_BIT + i);
        if (now != pads[port].shown) {
            pads[port].shown = now;
            fprintf(stderr, "port runtime: gamepads: gamepad %d: buttons %02x, a %d b %d x %d y %d black %d white %d "
                    "lt %d rt %d, sticks %d %d / %d %d\n", port + 1, buttons, analog[0], analog[1], analog[2], analog[3],
                    analog[4], analog[5], analog[6], analog[7], stick[0], stick[1], stick[2], stick[3]);
        }
    }
}

static void scan(void)
{
    static int has_last_model[PADS];
    static uint16_t last_model[PADS][2];
    int count = sdl.NumJoysticks();
    for (int index = 0; index < count; ++index) {
        int port = -1, held = 0;
        if (!sdl.IsGameController(index))
            continue;
        int32_t instance = sdl.JoystickGetDeviceInstanceID(index);
        for (int i = 0; i < PADS; ++i)
            held |= pads[i].controller && pads[i].instance == instance;
        if (held)
            continue;
        SDL_GameController *c = sdl.GameControllerOpen(index);
        if (!c)
            continue;
        uint16_t vendor = sdl.GameControllerGetVendor(c), product = sdl.GameControllerGetProduct(c);
        /* the port this make of pad had, when that is free */
        for (int i = 0; i < PADS && port < 0; ++i)
            if (has_last_model[i] && last_model[i][0] == vendor && last_model[i][1] == product)
                port = port_gamepad_claim_port(i);
        if (port < 0)
            port = port_gamepad_claim();
        if (port < 0 || port >= PADS) {
            sdl.GameControllerClose(c); /* all four taken: asked again later */
            continue;
        }
        port_gamepad_device(port);
        memset(&pads[port], 0, sizeof(pads[port]));
        pads[port].controller = c;
        pads[port].instance = sdl.JoystickInstanceID(sdl.GameControllerGetJoystick(c));
        pads[port].swap_xy = setting_is("HALO2_PORT_GAMEPAD_SWAP_XY", '1');
        has_last_model[port] = 1;
        last_model[port][0] = vendor;
        last_model[port][1] = product;
        const char *name = sdl.GameControllerName(c);
        fprintf(stderr, "port runtime: gamepads: gamepad %d: %s (%04x:%04x)\n", port + 1, name ? name : "?", vendor,
                product);
        publish(port);
    }
}

/* the game's motor speeds to the pads, when they changed or are about to run out */
static void motors(void)
{
    uint64_t now = milliseconds();
    for (int port = 0; port < PADS; ++port) {
        unsigned short left = 0, right = 0;
        if (!pads[port].controller)
            continue;
        port_gamepad_rumble(port, &left, &right);
        if (left == pads[port].left && right == pads[port].right &&
            (!(left | right) || now - pads[port].sent < RUMBLE_AGAIN))
            continue;
        /* left: the low frequency motor */
        sdl.GameControllerRumble(pads[port].controller, left, right, RUMBLE_LASTS);
        pads[port].left = left;
        pads[port].right = right;
        pads[port].sent = now;
    }
}

/* Refresh SDL's controller state and discard the queued joystick events. Return 1 when the state is ready.
   Call on the first thread with the lock held. If the window shuts down SDL after a failed start,
   disconnect the old controllers and restart the controller subsystem. Return 0 and stop polling if that fails. */
static int update(void)
{
    if (!sdl.WasInit(SDL_INIT_GAMECONTROLLER)) {
        for (int port = 0; port < PADS; ++port)
            if (pads[port].controller)
                forget_controller(port);
        if (!initialize())
            return running = 0;
    }
    sdl.GameControllerUpdate();
    /* nobody need read the events: the state is asked for. The window drops these too */
    sdl.FlushEvents(SDL_FIRST_JOYSTICK_EVENT, SDL_LAST_JOYSTICK_EVENT);
    return 1;
}

void PORT_HOST_CALL port_mac_gamepads_poll(void)
{
    static uint64_t scanned;
    if (!running || !pthread_main_np())
        return;
    uint64_t now = milliseconds();
    int search = now - scanned >= SCAN_INTERVAL_MS;
    /* without a window nothing else runs the first thread's loop, where the system tells of devices. Before the lock:
       what runs there may come back here (a window losing the focus stops the motors, send_rumble) */
    if (search)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0, true);
    pthread_mutex_lock(&lock);
    if (update()) {
        for (int port = 0; port < PADS; ++port)
            publish(port);
        if (search) {
            scanned = now;
            scan();
        }
        motors();
    }
    pthread_mutex_unlock(&lock);
}

static void PORT_HOST_CALL before_read(int port)
{
    if (!running || port < 0 || port >= PADS || !pthread_main_np())
        return;
    pthread_mutex_lock(&lock);
    if (pads[port].controller && update())
        publish(port);
    pthread_mutex_unlock(&lock);
}

/* Return true if the last speeds sent to any pad would run a motor. */
static int any_motor_running(void)
{
    for (int port = 0; port < PADS; ++port)
        if (pads[port].left || pads[port].right)
            return 1;
    return 0;
}

/* Send the requested motor speeds when the window loses or regains focus and when input.c stops all motors at exit.
   The runtime supplies zero speeds for gamepads while the player is away.
   If the last running motor stops, give the stop time to reach the pad.
   SDL may send the speeds from another thread, and the program ends soon after the last call. */
static void PORT_HOST_CALL send_rumble(void)
{
    if (!running)
        return;
    pthread_mutex_lock(&lock);
    int was_running = any_motor_running();
    motors();
    if (was_running && !any_motor_running())
        sdl.Delay(RUMBLE_STOP_MS);
    pthread_mutex_unlock(&lock);
}

/* Ctrl+C and kill end the program with no exit-time function: a save being written would be cut short, and a pad would
   go on as last told. So the save is waited for and the motors are stopped first, where the signal would have ended the
   program. The handler only writes the number to a pipe (raise() and kill alike reach it); a thread of its own does the
   rest and then lets the signal end the program. */
static int stops[2] = {-1, -1};

static void note_stop(int number)
{
    int kept = errno;
    char byte = (char)number;
    if (write(stops[1], &byte, 1) != 1)
        _exit(128 + number);
    errno = kept;
}

static void *stop_thread(void *unused)
{
    char byte;
    (void)unused;
    while (read(stops[0], &byte, 1) != 1)
        if (errno != EINTR)
            return NULL;
    port_files_finish();
    /* a stopped program must end even if the lock is never free */
    for (int tries = 0; tries < STOP_LOCK_ATTEMPTS; ++tries) {
        if (!pthread_mutex_trylock(&lock)) {
            int ran = 0;
            for (int port = 0; port < PADS; ++port)
                if (pads[port].controller && (pads[port].left | pads[port].right)) {
                    sdl.GameControllerRumble(pads[port].controller, 0, 0, 0);
                    ran = 1;
                }
            if (ran)
                sdl.Delay(RUMBLE_STOP_MS);
            break; /* the lock is kept: no motor starts again */
        }
        usleep(STOP_LOCK_RETRY_US);
    }
    signal(byte, SIG_DFL);
    kill(getpid(), byte);
    return NULL;
}

static void stop_on_signals(void)
{
    static const int numbers[] = {SIGINT, SIGTERM, SIGHUP};
    pthread_t thread;
    if (pipe(stops) || pthread_create(&thread, NULL, stop_thread, NULL))
        return;
    pthread_detach(thread);
    for (size_t i = 0; i < sizeof(numbers) / sizeof(numbers[0]); ++i) {
        struct sigaction now, ours;
        if (sigaction(numbers[i], NULL, &now) || now.sa_handler != SIG_DFL)
            continue;
        memset(&ours, 0, sizeof(ours));
        ours.sa_handler = note_stop;
        ours.sa_flags = SA_RESTART;
        sigaction(numbers[i], &ours, NULL);
    }
}

void port_evdev_start(void)
{
    static int asked;
    if (asked || !pthread_main_np())
        return;
    asked = 1;
    stop_on_signals();
    if (setting_is("HALO2_PORT_GAMEPADS", '0'))
        return;
    if (!load()) {
        fprintf(stderr, "port runtime: gamepads: no SDL library (brew install sdl2-compat); no gamepads\n");
        return;
    }
    if (!initialize())
        return;
    running = 1;
    port_gamepad_backend_calls(before_read, send_rumble);
    port_mac_gamepads_poll();
}
