/* port/runtime/windows/start_msvcrt.c: the start-up's part for an image
   linked against msvcrt.dll, the older Windows C library DLL (start.c is
   the rest). It has the DLL make the program's arguments and environment,
   as Microsoft's start-up for this DLL does: the DLL fills in its argument
   list only when asked (Wine's fills it in as it loads, so a run under
   Wine does not show the difference). The program is marked a console
   program first, so the DLL writes its own error messages (an abort, a
   pure virtual call) to the standard error rather than to a window. It
   also gives host code the DLL's standard output stream (host_windows.h's
   stdout). Plain C; only the compiler's own headers. Built only for
   Windows. */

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

/* msvcrt.dll's table of its three standard streams (input, output,
   error), one after another; a stream is 32 bytes in the 32-bit DLL */
typedef struct port_c_file port_c_file;
port_c_file *__cdecl __iob_func(void);
#define PORT_MSVCRT_STREAM_BYTES 32

int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment)
{
	struct port_msvcrt_start_info info = { 0 };
	__set_app_type(PORT_MSVCRT_CONSOLE_APP);
	/* the arguments as given: no file name patterns expanded */
	return __getmainargs(argc, argv, environment, 0, &info) < 0 ? -1 : 0;
}

/* the standard output: the table's second stream, the one printf writes
   to */
port_c_file *__cdecl port_windows_c_library_stdout(void);

port_c_file *__cdecl port_windows_c_library_stdout(void)
{
	return (port_c_file *)((char *)__iob_func() + PORT_MSVCRT_STREAM_BYTES);
}

#endif
