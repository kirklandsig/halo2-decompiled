// @flags /O2 /Ob1 /Gr
// A save write uses the existing directory unless a new display name requires a copy first.

#include "base_definitions.h"
#include "saved_game_file_tasks.h"

struct s_saved_game_file;
struct s_saved_game_file_location;
extern void *g_saved_game_storage_cache;
bool saved_game_file_get_location(long file_index, void *location);
bool saved_game_has_name_change(long file_index, word const *name);
void __stdcall saved_game_file_acquire_lock(long file_index, bool **lock);
s_saved_game_file *saved_game_file_new(s_saved_game_file *file, long flags, s_saved_game_file_location const *location);
s_saved_game_file *saved_game_file_new_from_id(s_saved_game_file *file, long flags, wchar_t const *display_name, s_saved_game_file_location const *location, void *buffer, bool *done);
bool saved_game_file_copy_begin(void *buffer, dword size, bool non_roamable, s_saved_game_file_task *task);

struct s_saved_game_write_location
{
    char directory_path[0x14];
    word display_name[0x12];
    long field_38;
    byte field_3c[4];
};

// The inline depth is set here to match the original's code.
#pragma inline_depth(1)
// A rename holds the file lock while the copy task uses the shared buffer in the save cache.
// @retail 0x2173d0
bool saved_game_file_write_async(long file_index, wchar_t const *new_name, void *buffer, dword size, s_saved_game_file_task *task)
{
    (void)&buffer;
    (void)&size;
    (void)&task;
    bool queued = false;
    s_saved_game_file_task *write_task = task;
    s_saved_game_write_location location;
    location.directory_path[0] = 0;
    location.display_name[0] = 0;
    if (saved_game_file_get_location(file_index, &location))
    {
        s_saved_game_file *file;
        if (saved_game_has_name_change(file_index, (word const *)new_name))
        {
            if (!g_saved_game_storage_cache)
                goto return_result;
            bool *lock_free;
            saved_game_file_acquire_lock(file_index, &lock_free);
            s_saved_game_file *file_storage = (s_saved_game_file *)((byte *)write_task + 8);
            if (!file_storage)
                goto return_result;
            file = saved_game_file_new_from_id(file_storage, file_index, new_name, (s_saved_game_file_location const *)&location, (byte *)g_saved_game_storage_cache + 0x4bf00, lock_free);
        }
        else
        {
            s_saved_game_file *file_storage = (s_saved_game_file *)((byte *)write_task + 8);
            if (!file_storage)
                goto return_result;
            file = saved_game_file_new(file_storage, file_index, (s_saved_game_file_location const *)&location);
        }
        if (file)
            queued = saved_game_file_copy_begin(buffer, size, false, write_task);
    }
return_result:
    return queued;
}
#pragma inline_depth(255)
