/* port/macos/pass/shared.h: the variables the game and the port's C both reach by name. Both are pointed at one fixed
   place in the window: link_game.py gives the image's name that address, host_bias.cpp puts it in the place of the
   host's variable. One name a line, 4 KB each, from SHARED_AT on; there is room for 16. */
#define SHARED_AT 0x1f000000u
#define SHARED_ROOM 0x10000u
SHARED("D3D__pDevice")
SHARED("D3D__RenderState")
SHARED("D3D__TextureState")
SHARED("D3D__DirtyFlags")
SHARED("D3DSIMPLERENDERSTATEENCODE")
SHARED("?m_PushSegmentSize@CDevice@D3D@@2KA")
SHARED("g_sound_processor_restart_count")
SHARED("port_xdevice_gamepad")
SHARED("port_xdevice_memory_unit")
SHARED("port_xdevice_voice_headphone")
SHARED("port_xdevice_voice_microphone")
