/* port/runtime/windows/start_msvcrt.c: the start-up's part for an image
   linked against msvcrt.dll, the older Windows C library DLL (start.c is
   the rest). It has the DLL make the program's arguments and environment,
   as Microsoft's start-up for this DLL does: the DLL fills in its argument
   list only when asked (Wine's fills it in as it loads, so a run under
   Wine does not show the difference). The program is marked a console
   program first, so the DLL writes its own error messages (an abort, a
   pure virtual call) to the standard error rather than to a window. Plain
   C; only the compiler's own headers. Built only for Windows. */

#ifdef _WIN32

/* msvcrt.dll's: _startupinfo holds the new-handler mode, 0: a failed
   malloc returns null */
struct port_msvcrt_start_info
{
	int malloc_handler_setting;
};
int __cdecl __getmainargs(int *argc, char ***argv, char ***environment, int expand_wildcards,
	struct port_msvcrt_start_info *info);
void __cdecl __set_app_type(int type);

#define PORT_MSVCRT_CONSOLE_APP 1

int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment)
{
	struct port_msvcrt_start_info info = { 0 };
	__set_app_type(PORT_MSVCRT_CONSOLE_APP);
	/* the arguments as given: no file name patterns expanded */
	return __getmainargs(argc, argv, environment, 0, &info) < 0 ? -1 : 0;
}

#endif
