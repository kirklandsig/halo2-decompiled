/* port/window/window_library_calls.c: the window library, SDL 2, loaded, and its calls
   taken in by their names (window_library.h). HALO2_PORT_WINDOW_LIBRARY names
   another file than the usual one. */

#ifndef _WIN32

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

#include "window_library.h"

#define PORT_WINDOW_LIBRARY_FILE "libSDL2-2.0.so.0"

struct port_library_calls port_library;
static void *port_library_loaded;
static const char *port_library_file; /* as it was asked for */

struct port_library_name
{
	void *call; /* its place in port_library */
	const char *name;
};

/* what no window can be without */
static const struct port_library_name port_library_needed[] = {
	{&port_library.start, "SDL_Init"},
	{&port_library.stop, "SDL_Quit"},
	{&port_library.error, "SDL_GetError"},
	{&port_library.set, "SDL_SetHint"},
	{&port_library.create_window, "SDL_CreateWindow"},
	{&port_library.set_size, "SDL_SetWindowSize"},
	{&port_library.get_size, "SDL_GetWindowSize"},
	{&port_library.minimum_size, "SDL_SetWindowMinimumSize"},
	{&port_library.set_fullscreen, "SDL_SetWindowFullscreen"},
	{&port_library.window_surface, "SDL_GetWindowSurface"},
	{&port_library.update_surface, "SDL_UpdateWindowSurface"},
	{&port_library.next_event, "SDL_PollEvent"},
	{&port_library.relative_mouse, "SDL_SetRelativeMouseMode"},
	{&port_library.window_flags, "SDL_GetWindowFlags"},
	{&port_library.window_number, "SDL_GetWindowID"},
	{&port_library.driver, "SDL_GetCurrentVideoDriver"},
	{&port_library.convert, "SDL_ConvertPixels"},
	{&port_library.version, "SDL_GetVersion"},
	{NULL, NULL}};

static const struct port_library_name port_library_optional[] = {
	{&port_library.load_opengl, "SDL_GL_LoadLibrary"},
	{&port_library.leave_opengl, "SDL_GL_UnloadLibrary"},
	{&port_library.destroy_window, "SDL_DestroyWindow"},
	{&port_library.size_in_pixels, "SDL_GetWindowSizeInPixels"},
	{&port_library.mouse_place, "SDL_GetMouseState"},
	{&port_library.put_pointer, "SDL_WarpMouseInWindow"},
	{&port_library.forget_events, "SDL_FlushEvent"},
	{&port_library.stop_text, "SDL_StopTextInput"},
	{&port_library.usable, "SDL_GetDisplayUsableBounds"},
	{&port_library.displays, "SDL_GetNumVideoDisplays"},
	{&port_library.window_display, "SDL_GetWindowDisplayIndex"},
	{&port_library.set_title, "SDL_SetWindowTitle"},
	{&port_library.hide_window, "SDL_HideWindow"},
	{&port_library.show_window, "SDL_ShowWindow"},
	{&port_library.get_place, "SDL_GetWindowPosition"},
	{&port_library.set_place, "SDL_SetWindowPosition"},
	{&port_library.saver_allowed, "SDL_IsScreenSaverEnabled"},
	{&port_library.saver_on, "SDL_EnableScreenSaver"},
	{&port_library.saver_off, "SDL_DisableScreenSaver"},
	{&port_library.get_memory, "SDL_GetMemoryFunctions"},
	{&port_library.set_memory, "SDL_SetMemoryFunctions"},
	{&port_library.watch, "SDL_AddEventWatch"},
	{NULL, NULL}};

/* what no renderer can be without, and what one may lack */
static const struct port_library_name port_library_renderer_needed[] = {
	{&port_library.create_renderer, "SDL_CreateRenderer"},
	{&port_library.destroy_renderer, "SDL_DestroyRenderer"},
	{&port_library.renderer_info, "SDL_GetRendererInfo"},
	{&port_library.output_size, "SDL_GetRendererOutputSize"},
	{&port_library.create_texture, "SDL_CreateTexture"},
	{&port_library.destroy_texture, "SDL_DestroyTexture"},
	{&port_library.update_texture, "SDL_UpdateTexture"},
	{&port_library.texture_blend, "SDL_SetTextureBlendMode"},
	{&port_library.draw_color, "SDL_SetRenderDrawColor"},
	{&port_library.viewport, "SDL_RenderSetViewport"},
	{&port_library.clear, "SDL_RenderClear"},
	{&port_library.copy, "SDL_RenderCopy"},
	{&port_library.present, "SDL_RenderPresent"},
	{&port_library.read_pixels, "SDL_RenderReadPixels"},
	{NULL, NULL}};

static const struct port_library_name port_library_renderer_optional[] = {
	{&port_library.texture_scale, "SDL_SetTextureScaleMode"},
	{&port_library.refresh_wait, "SDL_RenderSetVSync"},
	{&port_library.display_mode, "SDL_GetCurrentDisplayMode"},
	{&port_library.render_target, "SDL_SetRenderTarget"},
	{&port_library.driver_call, "SDL_GL_GetProcAddress"},
	{NULL, NULL}};

/* a table's calls looked up: the first name the library lacks, or NULL when it has them all */
static const char *port_library_find(const struct port_library_name *table)
{
	const char *lacks = NULL;
	for (; table->name; table++)
	{
		void *const found = dlsym(port_library_loaded, table->name);
		*(void **)table->call = found;
		if (!found && !lacks)
			lacks = table->name;
	}
	return lacks;
}

/* the library's file loaded: 1, or 0 with WHY it cannot be */
static int port_library_load(char *why, size_t room)
{
	const char *said;
	port_library_file = port_window_setting("HALO2_PORT_WINDOW_LIBRARY");
	if (!port_library_file)
		port_library_file = PORT_WINDOW_LIBRARY_FILE;
	port_library_loaded = dlopen(port_library_file, RTLD_NOW | RTLD_LOCAL);
	if (port_library_loaded)
		return 1;
	/* The loader may name a missing dependency first. Keep its words so the player
	   knows which file to look for. The Mac's names its own call first, whatever is wrong. */
	said = dlerror();
	if (said && (strncmp(said, "dlopen(", 7) == 0 ? strstr(said, "Library not loaded") != NULL :
		strncmp(said, port_library_file, strlen(port_library_file)) != 0))
		snprintf(why, room, "the window library %s cannot be loaded, as a library it needs is not there or not "
			"right (%s)", port_library_file, said);
	else if (said && !strstr(said, "No such file"))
		snprintf(why, room, "the window library cannot be loaded (%s)", said);
	else
		snprintf(why, room, "the window library %s is not there", port_library_file);
	return 0;
}

int port_library_take_calls(char *why, size_t room)
{
	const char *lacks;
	if (!port_library_load(why, room))
		return 0;
	lacks = port_library_find(port_library_needed);
	if (lacks)
	{
		snprintf(why, room, "the window library %s lacks a call the window needs (%s)", port_library_file, lacks);
		port_library_leave_calls();
		return 0;
	}
	port_library_find(port_library_optional);
	return 1;
}

void port_library_leave_calls(void)
{
	dlclose(port_library_loaded);
	port_library_loaded = NULL;
}

int port_library_take_renderer(void)
{
	port_library_find(port_library_renderer_optional);
	return !port_library_find(port_library_renderer_needed);
}

const char *port_library_file_name(void)
{
	const char *name = port_library_file, *at;
	for (at = port_library_file; *at; at++)
		if (*at == '/' || *at == '\\')
			name = at + 1;
	return name;
}

#endif
