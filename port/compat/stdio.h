/* Declare the game's file and print calls with the C calling convention.
   The port maps console paths and formats both narrow and 16-bit text.
   On 64-bit ARM it also unpacks arguments at the game's four-byte addresses. */

#ifndef PORT_STDIO_H
#define PORT_STDIO_H

#include "port_crt.h"

/* The game passes this handle back without inspecting it. */
typedef struct port_file FILE;

PORT_EXTERN_C_BEGIN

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
