#ifndef CAMERA_MODES_H
#define CAMERA_MODES_H

#include "base_definitions.h"

struct s_camera_mode_state
{
	byte initialized[4];
	real value;
	byte unknown08[4];
	void *proc;
	real first_person_fov;
	real value14;
	byte unknown18[0x58 - 0x18];
	word seat_phase;
	byte unknown5a[0x108 - 0x5a];
	byte flag108;
	byte unknown109[3];
	real value10c;
	byte unknown110[0x140 - 0x110];
};

struct s_camera_mode_globals
{
    union
    {
        dword data[0x143];
        struct
        {
            dword field_0;
            long mode;
            bool reset_pending;
            byte field_9[3];
            s_camera_mode_state entries[4];
        };
    };
};
extern s_camera_mode_globals g_camera_modes;
typedef char assert_entry_155760_size[(sizeof(s_camera_mode_state) == 0x140) ? 1 : -1];
typedef char assert_storage_4e8c38_size[(sizeof(s_camera_mode_globals) == 0x50c) ? 1 : -1];

#endif
