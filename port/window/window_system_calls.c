/* port/window/window_system_calls.c: fills the table of Windows calls in
   window_system.h. The program imports most calls directly. Looking them
   all up by name can look suspicious to a virus scanner.

   Four calls for display density are optional. We look them up at run
   time so the program can start on Windows versions that lack them. */

#ifdef _WIN32

#include <dlfcn.h>
#include <string.h>

#include "window_system.h"

struct port_system_calls port_system;
static void *port_system_user; /* the library that the four newer calls are looked up in */

/* Each table member and its Windows name. Tests on other systems define
   PORT_SYSTEM_OWN to supply their own calls.
   Use GetTickCount64 because the game's runtime defines GetTickCount. */
#define PORT_SYSTEM_CALLS(CALL) \
	CALL(register_class, RegisterClassExA) CALL(create, CreateWindowExA) \
	CALL(show_window, ShowWindow) CALL(peek, PeekMessageA) \
	CALL(dispatch, DispatchMessageA) CALL(default_answer, DefWindowProcA) \
	CALL(adjust, AdjustWindowRectEx) CALL(place, SetWindowPos) \
	CALL(get_dc, GetDC) CALL(release_dc, ReleaseDC) \
	CALL(load_cursor, LoadCursorA) CALL(clip, ClipCursor) \
	CALL(client, GetClientRect) CALL(to_screen, ClientToScreen) \
	CALL(show_cursor, ShowCursor) CALL(focus, GetFocus) \
	CALL(register_raw, RegisterRawInputDevices) CALL(raw_data, GetRawInputData) \
	CALL(stretch, StretchDIBits) CALL(stretch_mode, SetStretchBltMode) \
	CALL(set_long, SetWindowLongA) CALL(window_rect, GetWindowRect) \
	CALL(monitor_of, MonitorFromWindow) CALL(monitor_info, GetMonitorInfoA) \
	CALL(fill, PatBlt) CALL(metric, GetSystemMetrics) \
	CALL(parameter, SystemParametersInfoA) CALL(desktop, GetDesktopWindow) \
	CALL(iconic, IsIconic) CALL(density_aware, SetProcessDPIAware) \
	CALL(execution_state, SetThreadExecutionState) CALL(set_text, SetWindowTextA) \
	CALL(wait_message, GetMessageA) CALL(send, SendMessageTimeoutA) \
	CALL(post, PostMessageA) CALL(set_timer, SetTimer) \
	CALL(queue_status, GetQueueStatus) CALL(get_placement, GetWindowPlacement) \
	CALL(set_placement, SetWindowPlacement) CALL(map_key, MapVirtualKeyA) \
	CALL(key_now, GetKeyState) CALL(clip_now, GetClipCursor) \
	CALL(take_mouse, SetCapture) CALL(leave_mouse, ReleaseCapture) \
	CALL(no_ghost, DisableProcessWindowsGhosting) CALL(no_editor, ImmDisableIME) \
	CALL(module, GetModuleHandleA) CALL(front, GetForegroundWindow) \
	CALL(to_front, SetForegroundWindow) CALL(text_window, GetConsoleWindow) \
	CALL(owner, GetAncestor) \
	CALL(ticks, GetTickCount64)
#ifndef PORT_SYSTEM_OWN
#define PORT_SYSTEM_OWN(name) name
#define PORT_SYSTEM_DECLARE(member, name) __declspec(dllimport) __typeof__(*port_system.member) name;
PORT_SYSTEM_CALLS(PORT_SYSTEM_DECLARE)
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
#define STAND_IN(member, name) {#name, (void **)&port_system.member, NULL, NULL}
	STAND_IN(monitor_of, MonitorFromWindow),
	STAND_IN(monitor_info, GetMonitorInfoA),
	STAND_IN(window_rect, GetWindowRect),
	STAND_IN(metric, GetSystemMetrics),
	STAND_IN(parameter, SystemParametersInfoA),
	STAND_IN(set_text, SetWindowTextA),
	STAND_IN(density_aware, SetProcessDPIAware),
	STAND_IN(each_display, SetProcessDpiAwarenessContext),
	STAND_IN(window_density, GetDpiForWindow),
	STAND_IN(first_density, GetDpiForSystem),
	STAND_IN(adjust_for, AdjustWindowRectExForDpi),
	STAND_IN(place, SetWindowPos),
	STAND_IN(raw_data, GetRawInputData),
	STAND_IN(map_key, MapVirtualKeyA),
	STAND_IN(key_now, GetKeyState),
	STAND_IN(clip, ClipCursor),
	STAND_IN(clip_now, GetClipCursor),
	STAND_IN(take_mouse, SetCapture),
	STAND_IN(leave_mouse, ReleaseCapture),
	STAND_IN(no_ghost, DisableProcessWindowsGhosting),
	STAND_IN(ticks, GetTickCount64),
	STAND_IN(default_answer, DefWindowProcA),
	STAND_IN(peek, PeekMessageA),
	STAND_IN(wait_message, GetMessageA),
	STAND_IN(front, GetForegroundWindow),
	STAND_IN(to_front, SetForegroundWindow),
	STAND_IN(text_window, GetConsoleWindow),
	STAND_IN(owner, GetAncestor),
#undef STAND_IN
};
#define PORT_SYSTEM_STAND_INS (sizeof(port_system_stand_ins) / sizeof(port_system_stand_ins[0]))

/* Translate a test's non-null stand-in to the function pointer the backend should see. */
static void *port_system_replacement(void *stand_in)
{
	return stand_in == PORT_WINDOW_SYSTEM_LACKS ? NULL : stand_in;
}

/* Fills the table of Windows calls and substitutes any stand-ins supplied by a test. */
int port_system_take_calls(void)
{
	size_t i;
	port_system_user = dlopen("user32.dll", RTLD_NOW);
	if (!port_system_user)
		return 0;
#define PORT_SYSTEM_TAKE(member, name) port_system.member = PORT_SYSTEM_OWN(name);
	PORT_SYSTEM_CALLS(PORT_SYSTEM_TAKE)
#undef PORT_SYSTEM_TAKE
	*(void **)&port_system.each_display = dlsym(port_system_user, "SetProcessDpiAwarenessContext");
	*(void **)&port_system.window_density = dlsym(port_system_user, "GetDpiForWindow");
	*(void **)&port_system.first_density = dlsym(port_system_user, "GetDpiForSystem");
	*(void **)&port_system.adjust_for = dlsym(port_system_user, "AdjustWindowRectExForDpi");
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
	port_system_user = NULL;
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

#endif
