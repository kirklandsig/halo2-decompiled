/* port/compat/stdio.h: the file and formatted-print calls the game makes,
   each __cdecl (see port_crt.h). The host's C library provides the standard
   ones; the port's runtime defines the two Microsoft names, _vsnprintf for
   narrow text and _vsnwprintf for wide text (buffer, the most characters to
   write, format, argument list; the int result is used in two places), and
   fopen, which takes the console's paths, on every host. */

#ifndef PORT_STDIO_H
#define PORT_STDIO_H

#include "port_crt.h"

/* A file: the game only holds pointers to it and passes them back, so the
   type stays incomplete (the host's own is behind the pointer). */
typedef struct port_file FILE;

PORT_EXTERN_C_BEGIN

/* the game opens files by the console's drive paths: on every host the
   port's runtime maps them (see port_fopen there) */
FILE *__cdecl fopen(const char *name, const char *mode) PORT_RUNTIME(fopen);
int __cdecl fclose(FILE *file);
size_t __cdecl fread(void *data, size_t size, size_t count, FILE *file);
size_t __cdecl fwrite(const void *data, size_t size, size_t count, FILE *file);
#ifdef PORT_ARM64_32
int __cdecl fseek(FILE *file, long offset, int origin) PORT_RUNTIME(fseek);
#else
int __cdecl fseek(FILE *file, long offset, int origin);
#endif
long __cdecl ftell(FILE *file);
int __cdecl fflush(FILE *file);
char *__cdecl fgets(char *text, int count, FILE *file);
int __cdecl fscanf(FILE *file, const char *format, ...);

int __cdecl printf(const char *format, ...);
int __cdecl sprintf(char *buffer, const char *format, ...);
#ifdef PORT_ARM64_32
/* A game va_list is already the argument of the converted sprintf. */
int __cdecl vsprintf(char *buffer, const char *format, va_list arguments) __asm__("port_values_sprintf");
#else
int __cdecl vsprintf(char *buffer, const char *format, va_list arguments);
#endif

/* Microsoft's names: at most count characters, and no zero at the end when
   the text fills the buffer (-1 when it does not fit) */
int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
int __cdecl _vsnwprintf(wchar_t *buffer, size_t count, const wchar_t *format, va_list arguments);

PORT_EXTERN_C_END

#endif /* PORT_STDIO_H */
