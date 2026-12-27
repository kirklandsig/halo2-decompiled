/* port/runtime/windows/start_ucrtbase.c: the start-up's part for an image
   linked against ucrtbase.dll, today's Windows C library DLL (start.c is the
   rest). It has the DLL make the program's arguments and environment, gives
   host code the DLL's standard output stream (host_windows.h's stdout), and
   has the five C calls that the game makes by name and this DLL does not
   export. Plain C; only the compiler's own headers. Built only for Windows. */

#ifdef _WIN32

#include <stdarg.h>

typedef struct port_c_file port_c_file;

/* ---- ucrtbase.dll's ---- */

void __cdecl _set_app_type(int type);
unsigned int __cdecl _set_abort_behavior(unsigned int flags, unsigned int mask);
int __cdecl _configure_narrow_argv(int mode);
int __cdecl _initialize_narrow_environment(void);
int *__cdecl __p___argc(void);
char ***__cdecl __p___argv(void);
char ***__cdecl __p__environ(void);
int __cdecl _crt_atexit(void (__cdecl *function)(void));
port_c_file *__cdecl __acrt_iob_func(unsigned int index);
int __cdecl __stdio_common_vfprintf(unsigned long long options, port_c_file *stream, const char *format,
	void *locale, va_list arguments);
int __cdecl __stdio_common_vfscanf(unsigned long long options, port_c_file *stream, const char *format,
	void *locale, va_list arguments);
int __cdecl __stdio_common_vsprintf(unsigned long long options, char *buffer, unsigned int size,
	const char *format, void *locale, va_list arguments);

#define PORT_UCRT_CONSOLE_APP 1
#define PORT_UCRT_CALL_REPORTFAULT 2
#define PORT_UCRT_ARGUMENTS_AS_GIVEN 1 /* no file name patterns expanded */

/* ---- the start ---- */

/* Sets up the C library and supplies the program's arguments and environment.
   Returns 0 on success or -1 if either setup call fails.
   Microsoft's DLL makes the arguments and environment only when asked.
   Wine's DLL makes them as it loads.
   Marking the program as a console program directs the DLL's own error
   messages to standard error instead of a window. Disabling fault reports
   makes abort exit with status 3, as it does in msvcrt.dll. Otherwise the
   DLL reports a fault to the system, which may show an error window. */
int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment);

int __cdecl port_windows_c_library_start(int *argc, char ***argv, char ***environment)
{
	_set_app_type(PORT_UCRT_CONSOLE_APP);
	_set_abort_behavior(0, PORT_UCRT_CALL_REPORTFAULT);
	if (_configure_narrow_argv(PORT_UCRT_ARGUMENTS_AS_GIVEN) != 0 || _initialize_narrow_environment() != 0)
		return -1;
	*argc = *__p___argc();
	*argv = *__p___argv();
	*environment = *__p__environ();
	return 0;
}

/* the standard output: the DLL's stream 1, the one printf writes to */
port_c_file *__cdecl port_windows_c_library_stdout(void);

port_c_file *__cdecl port_windows_c_library_stdout(void)
{
	return __acrt_iob_func(1);
}

/* ---- the five calls ----

   A build with Microsoft's own library files takes them from the library's
   static part. Here each is made over the call that the DLL exports for it.
   Without them a link takes sprintf and vsprintf from ntdll.dll's export
   list, which are other calls. The game asks for little: atexit for the
   destructors of its static objects (clang registers them so), printf with
   "%s" (havok_debug_writer.cpp), fscanf with "%*s\n%*s\n" (game_loop.cpp),
   sprintf with "%02x%c" and vsprintf with "0x%x" (havok_string_format). So the
   DLL's option words are 0, its standard rules: these formats come out alike
   under any of them. */

/* registered in the table the DLL's _cexit runs */
int __cdecl atexit(void (__cdecl *function)(void))
{
	return _crt_atexit(function);
}

int __cdecl printf(const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = __stdio_common_vfprintf(0, port_windows_c_library_stdout(), format, 0, arguments);
	va_end(arguments);
	return result;
}

/* Reads formatted input from the supplied stream.
   The linker sees _fscanf. The separate C name keeps the compiler from
   treating this as the standard declaration, which needs stdio.h's FILE. */
int __cdecl port_ucrt_fscanf(port_c_file *stream, const char *format, ...) __asm__("_fscanf");

int __cdecl port_ucrt_fscanf(port_c_file *stream, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = __stdio_common_vfscanf(0, stream, format, 0, arguments);
	va_end(arguments);
	return result;
}

/* Writes the complete formatted string to buffer.
   The caller must provide enough space. The DLL gets no size limit,
   just as it does in the inline sprintf in Microsoft's newer headers. */
int __cdecl vsprintf(char *buffer, const char *format, va_list arguments)
{
	return __stdio_common_vsprintf(0, buffer, (unsigned int)-1, format, 0, arguments);
}

int __cdecl sprintf(char *buffer, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = vsprintf(buffer, format, arguments);
	va_end(arguments);
	return result;
}

#endif
