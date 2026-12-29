/* This file gives runtime_game_test.cpp the PC's own results to compare with
   port/link/game_runtime.c. It builds like the port's C files, so a plain
   function name here calls the PC's library.
   The printf, sprintf and fscanf calls pass their arguments on as they are.
   game_runtime.c passes them on as an argument list.

   Builds with Linux names also compare C++ allocation and deletion,
   64-bit division and the exit status of a child that calls __cxa_pure_virtual.
   With Linux names, only clang builds compare floorf. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int port_test_host_atoi(const char *text) { return atoi(text); }
void *port_test_host_calloc(size_t count, size_t size) { return calloc(count, size); }
void port_test_host_free(void *address) { free(address); }
FILE *port_test_host_fopen(const char *name, const char *mode) { return fopen(name, mode); }
int port_test_host_fclose(FILE *file) { return fclose(file); }
int port_test_host_fflush(FILE *file) { return fflush(file); }
char *port_test_host_fgets(char *text, int count, FILE *file) { return fgets(text, count, file); }
size_t port_test_host_fread(void *data, size_t size, size_t count, FILE *file)
{
	return fread(data, size, count, file);
}
size_t port_test_host_fwrite(const void *data, size_t size, size_t count, FILE *file)
{
	return fwrite(data, size, count, file);
}
int port_test_host_fseek(FILE *file, long offset, int origin) { return fseek(file, offset, origin); }
long port_test_host_ftell(FILE *file) { return ftell(file); }
int port_test_host_fscanf_none(FILE *file, const char *format) { return fscanf(file, format); }
int port_test_host_fscanf_long(FILE *file, const char *format, long *value) { return fscanf(file, format, value); }
int port_test_host_printf_text(const char *format, const char *text) { return printf(format, text); }
int port_test_host_sprintf_byte(char *buffer, const char *format, int byte, int separator)
{
	return sprintf(buffer, format, byte, separator);
}
int port_test_host_sprintf_width(char *buffer, const char *format, int width, const char *text)
{
	return sprintf(buffer, format, width, text);
}
int port_test_host_vsprintf(char *buffer, const char *format, va_list arguments)
{
	return vsprintf(buffer, format, arguments);
}
char *port_test_host_strchr(const char *text, int character) { return strchr(text, character); }
char *port_test_host_strcpy(char *destination, const char *source) { return strcpy(destination, source); }
int port_test_host_strncmp(const char *a, const char *b, size_t count) { return strncmp(a, b, count); }
#if defined(PORT_GAME_RUNTIME_LINUX_NAMES)
/* what only a build with Linux names calls: floorf; operator new and new[], in the form
   that gives null where there is no memory; operator delete and delete[]; the 64-bit
   divisions */
float port_test_host_floorf(float x) { return floorf(x); }
float port_test_host_floor_float(float x) { return (float)floor((double)x); }
extern const char port_test_host_nothrow __asm__("_ZSt7nothrow");
void *port_test_host_nothrow_new(size_t size, const void *nothrow) __asm__("_ZnwjRKSt9nothrow_t");
void *port_test_host_nothrow_new_array(size_t size, const void *nothrow) __asm__("_ZnajRKSt9nothrow_t");
void port_test_host_plain_delete(void *block) __asm__("_ZdlPv");
void port_test_host_plain_delete_array(void *block) __asm__("_ZdaPv");
void *port_test_host_new(size_t size) { return port_test_host_nothrow_new(size, &port_test_host_nothrow); }
void *port_test_host_new_array(size_t size) { return port_test_host_nothrow_new_array(size, &port_test_host_nothrow); }
void port_test_host_delete(void *block) { port_test_host_plain_delete(block); }
void port_test_host_delete_array(void *block) { port_test_host_plain_delete_array(block); }
long long port_test_host_divdi3(long long dividend, long long divisor) { return dividend / divisor; }
unsigned long long port_test_host_udivdi3(unsigned long long dividend, unsigned long long divisor)
{
	return dividend / divisor;
}
/* the status of a child process that calls __cxa_pure_virtual */
void __cxa_pure_virtual(void);
int fork(void);
int waitpid(int pid, int *status, int options);
void _exit(int status);
int setrlimit(int resource, const void *limit);
int port_test_host_pure_virtual_status(void)
{
	int status = -1, pid = fork();
	if (pid == 0) {
		static const unsigned long no_core[2] = { 0, 0 };
		setrlimit(4, no_core);  /* 4: RLIMIT_CORE */
		__cxa_pure_virtual();
		_exit(0);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid)
		return -1;
	return status;
}
#endif
