/* The static memory pool: one block of memory that program_initialize allocates when the game starts, and
   from which mainly the sound code cuts its record pools and buffers one after another. Nothing is given
   back before the game ends. */

#ifndef POOL_STORAGE_H
#define POOL_STORAGE_H
#include "layout_checks.h"
#include "base_definitions.h"
struct s_pool_storage
{
    /* set by static_memory_pool_mark_initialized; only the first byte is written */
    union
    {
        dword initialized;
        struct { bool initialized_byte; byte unknown_1[3]; } legacy;
    } flags;
    /* the address of the block, which has 0x23000 bytes */
    dword base;
    /* The next allocation starts at base + size before alignment. */
    long size;
    /* The checksum includes each allocation's size and padding in allocation order. */
    dword checksum;
};

extern s_pool_storage g_game_state_block;
CHECK_OFFSET(s_pool_storage, flags, 0);
CHECK_OFFSET(s_pool_storage, base, 4);
CHECK_OFFSET(s_pool_storage, size, 8);
CHECK_OFFSET(s_pool_storage, checksum, 12);
CHECK_SIZE(s_pool_storage, 0x10);
#endif
