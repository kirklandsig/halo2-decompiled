/* What the speaker query (output_windows.c) and the music decoder (music_windows.c) share to use COM,
   Windows' way to call objects through tables of methods: identifiers, error results and calls. */
#ifndef PORT_SOUND_COM_WINDOWS_H
#define PORT_SOUND_COM_WINDOWS_H

/* Error results shared by the host calls and the tests that simulate them. */
#define com_no_interface ((long)0x80004002)
#define com_failed ((long)0x80004005)
#define com_invalid_argument ((long)0x80070057)

struct component_id { unsigned long first; unsigned short second, third; unsigned char rest[8]; };
/* The place of Release in an object's table of methods. */
enum { call_release = 2 };
enum { com_multithreaded = 0 }; /* CoInitializeEx threading model */
typedef unsigned long(__stdcall *release_call)(void *self);
typedef long(__stdcall *com_initialize_ex_call)(void *reserved, unsigned long model);
typedef void(__stdcall *com_uninitialize_call)(void);

static inline void *table_call(void *object, unsigned place)
{
    return (*(void ***)object)[place];
}

static inline void release(void *object)
{
    ((release_call)table_call(object, call_release))(object);
}

#endif
