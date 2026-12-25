/* COM identifiers and the calls shared by the speaker query and music decoder. */
#ifndef PORT_SOUND_COM_WINDOWS_H
#define PORT_SOUND_COM_WINDOWS_H

struct component_id { unsigned long first; unsigned short second, third; unsigned char rest[8]; };
enum { call_release = 2 };
typedef unsigned long(__stdcall *release_call)(void *self);
typedef long(__stdcall *setup_call)(void *reserved, unsigned long model);
typedef void(__stdcall *undo_call)(void);

static void *table_call(void *object, unsigned place)
{
    return (*(void ***)object)[place];
}

static void release(void *object)
{
    ((release_call)table_call(object, call_release))(object);
}

#endif
