#ifndef RESET_STORAGE_H
#define RESET_STORAGE_H

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include <stddef.h>




/* g_4858b8 (0x4858b8, still a separate global) probably sits in address-taken storage too, just ahead of this block:
   file-scope pointers to g_4858b8, g_4858c4 and g_4858c8 moved 0x19530 the same way for all three. */
struct s_vector_pair_485944
{
    vector3f first;
    vector3f second;
};

struct s_reset_storage
{
    /* the shader pointer at 0x4858c4 shares this storage: callers reload it after a call that writes
       another member (0x3a550 after 0x1bd50, which writes input_masks) */
    byte *unknown_4858c4;
    short unknown_4858c8;
    byte unknown_4858ca[0x4858cc - 0x4858ca];
    long unknown_4858cc;
    bool unknown_4858d0;
    byte unknown_4858d1[0x485934 - 0x4858d1];
    point3f unknown_485934;
    real unknown_485940;
    s_vector_pair_485944 unknown_485944;
    real unknown_48595c;
    real unknown_485960;
    real unknown_485964[6];
    real unknown_48597c[36];
    /* the light block that 0x4a1e0 fills: the previous and current vectors passed to 0x497a0, its mode, and the
       light's scales; address-taken, so every other store and load may alias it */
    real unknown_485a0c[8];
    long unknown_485a2c;
    real unknown_485a30;
    real unknown_485a34;
    real unknown_485a38;
    real unknown_485a3c;
    real unknown_485a40;
    byte unknown_485a44;
    byte unknown_485a45[0x485a60 - 0x485a45];
    long unknown_485a60;
    long unknown_485a64;
    long unknown_485a68;
    real unknown_485a6c;
    real unknown_485a70;
    byte unknown_485a74[0x485b48 - 0x485a74];
    union
    {
        byte data[0x1fc0];
        struct
        {
            byte unknown_0[0x30];
            dword input_masks[5];
            byte unknown_44[0x1740 - 0x44];
            dword texture_masks[17][32];
        } layout;
        struct { byte value[0x1fc0]; } field_0;
    };
};

extern s_reset_storage g_reset_storage;
#define g_485b48 (g_reset_storage.field_0.value)
#define g_4858c4 (g_reset_storage.unknown_4858c4)
#define g_4858c8 (g_reset_storage.unknown_4858c8)
#define g_4858cc (g_reset_storage.unknown_4858cc)
#define g_4858d0 (g_reset_storage.unknown_4858d0)
#define g_485934 (g_reset_storage.unknown_485934)
#define g_485940 (g_reset_storage.unknown_485940)
#define g_485944_pair (g_reset_storage.unknown_485944)
#define g_485944 (g_reset_storage.unknown_485944.first)
#define g_485950 (g_reset_storage.unknown_485944.second)
#define g_48595c (g_reset_storage.unknown_48595c)
#define g_485960 (g_reset_storage.unknown_485960)
#define g_485964 (g_reset_storage.unknown_485964)
#define g_48597c (g_reset_storage.unknown_48597c)
#define g_485a0c (g_reset_storage.unknown_485a0c)
#define g_485a2c (g_reset_storage.unknown_485a2c)
#define g_485a30 (g_reset_storage.unknown_485a30)
#define g_485a34 (g_reset_storage.unknown_485a34)
#define g_485a38 (g_reset_storage.unknown_485a38)
#define g_485a3c (g_reset_storage.unknown_485a3c)
#define g_485a40 (g_reset_storage.unknown_485a40)
#define g_485a44 (g_reset_storage.unknown_485a44)
#define g_485a60 (g_reset_storage.unknown_485a60)
#define g_485a64 (g_reset_storage.unknown_485a64)
#define g_485a68 (g_reset_storage.unknown_485a68)
#define g_485a6c (g_reset_storage.unknown_485a6c)
#define g_485a70 (g_reset_storage.unknown_485a70)

typedef char assert_reset_size[(sizeof(s_reset_storage) == 0x1fc0 + 0x284) ? 1 : -1];

typedef char assert_reset_light_block[(offsetof(s_reset_storage, unknown_485a0c) == 0x485a0c - 0x4858c4 &&
    offsetof(s_reset_storage, unknown_485a44) == 0x485a44 - 0x4858c4 &&
    offsetof(s_reset_storage, unknown_4858cc) == 0x4858cc - 0x4858c4 &&
    offsetof(s_reset_storage, unknown_48597c) == 0x48597c - 0x4858c4) ? 1 : -1];
#define g_485b78 (g_reset_storage.layout.input_masks)
#define g_487288 (g_reset_storage.layout.texture_masks)
typedef char assert_reset_input_masks[(offsetof(s_reset_storage, layout.input_masks) == 0x284 + 0x30) ? 1 : -1];
typedef char assert_reset_texture_masks[(offsetof(s_reset_storage, layout.texture_masks) == 0x284 + 0x1740) ? 1 : -1];
#endif
