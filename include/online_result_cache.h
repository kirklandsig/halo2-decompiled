#pragma once
/* The online result cache: the server list a stats query returns, and the
   one server whose key and address are registered. */
#include <xtl.h>

#pragma pack(push, 2)
struct s_online_cached_result
{
    unsigned __int64 entity;
    word unknown08;
    XNADDR address;
    word unknown2e;
    XNKID key_id;
    word unknown38;
    XNKEY key;
};
#pragma pack(pop)
typedef char online_cached_result_size[sizeof(s_online_cached_result) == 0x4a ? 1 : -1];

struct s_online_result_list
{
    s_online_cached_result results[8];
    dword count;
    long registered_index;
    IN_ADDR registered_address;
    long key_count;
};
typedef char online_result_list_size[sizeof(s_online_result_list) == 0x260 ? 1 : -1];

/* One object in retail, 0x268 bytes from 0x510580: 0x8d9f0 clears it whole. */
struct s_online_result_cache
{
    bool valid;         /* the upload server list is valid */
    long server_list_task;    /* the online task that queries the server list, or NONE */
    s_online_result_list list;
};
typedef char online_result_cache_size[sizeof(s_online_result_cache) == 0x268 ? 1 : -1];

extern s_online_result_cache g_online_result_cache;
#define g_online_upload_server_list_valid (g_online_result_cache.valid)
#define g_online_upload_server_list_task (g_online_result_cache.server_list_task)
#define g_online_upload_server_list (g_online_result_cache.list)
