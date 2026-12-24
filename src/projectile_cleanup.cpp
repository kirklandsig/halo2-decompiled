// @flags /O2 /arch:SSE /Gr
#include "object_iterator.h"
#include "globals.h"

void __stdcall object_request_deletion(long object_index);

struct s_projectile_cleanup_iterator
{
    s_object *datum;
    s_object_table_cursor iterator;
};

// Runs object_request_deletion on every projectile unless the game is in mode 4.
// @retail 0xf8190
void projectile_delete_all(void)
{
    if (g_current_game_options->mode != 4)
    {
        s_projectile_cleanup_iterator iterator;
        object_iterator_new(&iterator.iterator, 0x20, 0);
        while (iterator.datum = object_advance_walk(&iterator.iterator))
            object_request_deletion(iterator.iterator.object_index);
    }
}
