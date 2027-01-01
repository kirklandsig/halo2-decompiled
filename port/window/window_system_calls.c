/* port/window/window_system_calls.c: fills the table of Windows calls in
   window_system.h. The program imports most calls directly. Looking them
   all up by name can look suspicious to a virus scanner.

   Four calls for display density are optional. We look them up at run
   time so the program can start on Windows versions that lack them.
   We look up a call that only Wine has too: it tells whether this is Wine.

   The clock and the wait that the other files share are here as well
   (port_system_now, port_system_wait). */

#ifdef _WIN32

#include <dlfcn.h> /* on Windows the port's own, port/runtime/windows/dlfcn.h */
#include <string.h>
#include <time.h>

#include "window_system.h"

struct port_system_calls port_system;
/* the libraries that the four newer calls and Wine's own are looked up in */
static void *port_system_user, *port_system_ntdll;

/* These three lists pair the Windows calls with their table members.
   The program imports the FIXED and REPLACEABLE calls and looks up the
   OPTIONAL ones at run time. It looks up wine_version separately in ntdll.dll.
   port_window_system_stand_in can replace the REPLACEABLE and OPTIONAL
   calls and wine_version. The FIXED calls stay in place.
   Tests on other systems define PORT_SYSTEM_OWN to supply their own calls.
   Use GetTickCount64 because the game's runtime defines GetTickCount. */
#define PORT_SYSTEM_FIXED_IMPORTS(CALL) \
	CALL(register_class, RegisterClassExA) CALL(create, CreateWindowExA) \
	CALL(show_window, ShowWindow) CALL(dispatch, DispatchMessageA) \
	CALL(adjust, AdjustWindowRectEx) CALL(get_dc, GetDC) \
	CALL(release_dc, ReleaseDC) CALL(load_cursor, LoadCursorA) CALL(load_icon, LoadIconA) \
	CALL(client, GetClientRect) CALL(to_screen, ClientToScreen) \
	CALL(show_cursor, ShowCursor) CALL(focus, GetFocus) \
	CALL(register_raw, RegisterRawInputDevices) CALL(stretch, StretchDIBits) \
	CALL(stretch_mode, SetStretchBltMode) CALL(set_long, SetWindowLongA) \
	CALL(fill, PatBlt) CALL(desktop, GetDesktopWindow) \
	CALL(iconic, IsIconic) CALL(execution_state, SetThreadExecutionState) \
	CALL(send, SendMessageTimeoutA) CALL(post, PostMessageA) \
	CALL(set_timer, SetTimer) CALL(queue_status, GetQueueStatus) \
	CALL(get_placement, GetWindowPlacement) CALL(set_placement, SetWindowPlacement) \
	CALL(no_editor, ImmDisableIME) CALL(module, GetModuleHandleA)

#define PORT_SYSTEM_REPLACEABLE_IMPORTS(CALL) \
	CALL(monitor_of, MonitorFromWindow) CALL(monitor_info, GetMonitorInfoA) \
	CALL(window_rect, GetWindowRect) CALL(metric, GetSystemMetrics) \
	CALL(parameter, SystemParametersInfoA) CALL(set_text, SetWindowTextA) \
	CALL(density_aware, SetProcessDPIAware) CALL(place, SetWindowPos) \
	CALL(raw_data, GetRawInputData) CALL(map_key, MapVirtualKeyA) \
	CALL(key_now, GetKeyState) CALL(clip, ClipCursor) \
	CALL(clip_now, GetClipCursor) CALL(put_pointer, SetCursorPos) \
	CALL(take_mouse, SetCapture) CALL(leave_mouse, ReleaseCapture) \
	CALL(no_ghost, DisableProcessWindowsGhosting) \
	CALL(ticks, GetTickCount64) CALL(default_answer, DefWindowProcA) \
	CALL(peek, PeekMessageA) CALL(wait_message, GetMessageA) \
	CALL(front, GetForegroundWindow) CALL(to_front, SetForegroundWindow) \
	CALL(text_window, GetConsoleWindow) CALL(owner, GetAncestor)

#define PORT_SYSTEM_OPTIONAL_CALLS(CALL) \
	CALL(each_display, SetProcessDpiAwarenessContext) CALL(window_density, GetDpiForWindow) \
	CALL(first_density, GetDpiForSystem) CALL(adjust_for, AdjustWindowRectExForDpi)

#ifndef PORT_SYSTEM_OWN
#define PORT_SYSTEM_OWN(name) name
#define PORT_SYSTEM_DECLARE(member, name) __declspec(dllimport) __typeof__(*port_system.member) name;
PORT_SYSTEM_FIXED_IMPORTS(PORT_SYSTEM_DECLARE)
PORT_SYSTEM_REPLACEABLE_IMPORTS(PORT_SYSTEM_DECLARE)
#undef PORT_SYSTEM_DECLARE
#endif

/* Only these calls can be replaced through port_window_system_stand_in. Each entry points to a slot
   in port_system. At opening we save the original call in own before
   installing any stand_in the test has supplied. */
static struct
{
	const char *name;
	void **call;
	void *own, *stand_in;
} port_system_stand_ins[] = {
#define STAND_IN(member, name) {#name, (void **)&port_system.member, NULL, NULL},
	PORT_SYSTEM_REPLACEABLE_IMPORTS(STAND_IN)
	PORT_SYSTEM_OPTIONAL_CALLS(STAND_IN)
	STAND_IN(wine_version, wine_get_version)
#undef STAND_IN
};
#define PORT_SYSTEM_STAND_INS (sizeof(port_system_stand_ins) / sizeof(port_system_stand_ins[0]))

/* Translate a test's non-null stand-in to the function pointer the backend should see. */
static void *port_system_replacement(void *stand_in)
{
	return stand_in == PORT_WINDOW_SYSTEM_LACKS ? NULL : stand_in;
}

/* Fill the table of Windows calls and install any stand-ins supplied
   by a test. Return 0 if user32.dll fails to load. Otherwise return 1,
   even if the optional display density calls or Wine's call are absent. */
int port_system_take_calls(void)
{
	size_t i;
	port_system_user = dlopen("user32.dll", RTLD_NOW);
	if (!port_system_user)
		return 0;
#define PORT_SYSTEM_TAKE(member, name) port_system.member = PORT_SYSTEM_OWN(name);
	PORT_SYSTEM_FIXED_IMPORTS(PORT_SYSTEM_TAKE)
	PORT_SYSTEM_REPLACEABLE_IMPORTS(PORT_SYSTEM_TAKE)
#undef PORT_SYSTEM_TAKE
#define PORT_SYSTEM_LOOK_UP(member, name) *(void **)&port_system.member = dlsym(port_system_user, #name);
	PORT_SYSTEM_OPTIONAL_CALLS(PORT_SYSTEM_LOOK_UP)
#undef PORT_SYSTEM_LOOK_UP
	port_system_ntdll = dlopen("ntdll.dll", RTLD_NOW);
	if (port_system_ntdll)
		*(void **)&port_system.wine_version = dlsym(port_system_ntdll, "wine_get_version");
	for (i = 0; i < PORT_SYSTEM_STAND_INS; i++)
	{
		void *stand_in = port_system_stand_ins[i].stand_in;
		port_system_stand_ins[i].own = *port_system_stand_ins[i].call;
		if (stand_in)
			*port_system_stand_ins[i].call = port_system_replacement(stand_in);
	}
	return 1;
}

void port_system_leave_calls(void)
{
	dlclose(port_system_user);
	if (port_system_ntdll)
		dlclose(port_system_ntdll);
	port_system_user = port_system_ntdll = NULL;
}

/* Replace a call by its Windows name, even before the window opens.
   NULL restores the original. PORT_WINDOW_SYSTEM_LACKS simulates a missing
   call. Return 1 if the name is in the table. */
int port_window_system_stand_in(const char *name, void *call)
{
	size_t i;
	for (i = 0; i < PORT_SYSTEM_STAND_INS; i++)
		if (name && strcmp(name, port_system_stand_ins[i].name) == 0)
		{
			port_system_stand_ins[i].stand_in = call;
			if (call)
				*port_system_stand_ins[i].call = port_system_replacement(call);
			else if (port_system_user)
				*port_system_stand_ins[i].call = port_system_stand_ins[i].own;
			return 1;
		}
	return 0;
}

/* Returns the current time in milliseconds on the clock used for message timestamps. */
uint32_t port_system_now(void)
{
	return (uint32_t)port_system.ticks();
}

#define PORT_SYSTEM_WAIT_STEP_NS 10000000L /* between two looks at the queue */
#define PORT_SYSTEM_NOBODYS 0xbfffu        /* a message the port never sends */
void port_system_wait(uint32_t milliseconds)
{
	const struct timespec step = {0, PORT_SYSTEM_WAIT_STEP_NS};
	const uint32_t from = port_system_now();
	struct port_system_message message;
	do
	{
		/* Check for a message the port never sends so Wine has to contact the
		   desktop. A check for any message can return immediately if
		   one is already waiting. The desktop then misses the window's
		   requests. The check also lets this thread answer requests
		   from other threads without removing queued messages. */
		port_system.peek(&message, NULL, PORT_SYSTEM_NOBODYS, PORT_SYSTEM_NOBODYS, PORT_SYSTEM_LEAVE);
		nanosleep(&step, NULL);
	} while (port_system_now() - from < milliseconds);
}

#endif
