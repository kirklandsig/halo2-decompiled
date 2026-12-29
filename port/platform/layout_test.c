/* The platform layer's record layouts, checked while compiling: selected sizes
   and places the headers' comments give from the game's code, in one table.
   test.py builds this file for 32-bit targets: as
   the game's C++ in its Windows and Linux forms, and as the Linux host's C, which
   aligns a 64-bit integer to 4 bytes where the game's build aligns it to 8.
   A record whose fields move between them would have the game and the
   runtime read different words. Compiling is the whole test: SIZE and PLACE
   each declare an array type, and a wrong size or place gives it the size -1,
   which the compiler refuses. */
#include <stddef.h>

#include "xtl.h"
#include "xonline.h"
#ifdef __cplusplus
#include "xhv.h" /* the voice engine is a C++ class */
#endif

#define PORT_JOIN2(a, b) a##b
#define PORT_JOIN(a, b) PORT_JOIN2(a, b)
#define SIZE(type, size) typedef char PORT_JOIN(size_line_, __LINE__)[sizeof(type) == (size) ? 1 : -1]
#define PLACE(type, field, place) typedef char PORT_JOIN(place_line_, __LINE__)[offsetof(type, field) == (place) ? 1 : -1]

/* words the game stores through a pointer of another type */
SIZE(BYTE, 1);
SIZE(WORD, 2);
SIZE(WCHAR, 2);
SIZE(BOOL, 4);
SIZE(DWORD, 4);
SIZE(LONG, 4);
SIZE(HRESULT, 4);
SIZE(HANDLE, 4);
SIZE(ULONGLONG, 8);
SIZE(FILETIME, 8);
SIZE(ULARGE_INTEGER, 8);
SIZE(SYSTEMTIME, 0x10);

/* graphics_device.h, graphics_setup.h */
SIZE(struct D3DResource, 0xc);
PLACE(struct D3DResource, Common, 0);
PLACE(struct D3DResource, Data, 4);
PLACE(struct D3DResource, Lock, 8);
SIZE(struct D3DPalette, 0xc);
PLACE(struct D3DPalette, Data, 4);
PLACE(struct D3DPixelContainer, Lock, 8);
PLACE(struct D3DPixelContainer, Format, 0xc);
PLACE(struct D3DPixelContainer, Size, 0x10);
SIZE(struct D3DTexture, 0x14);
SIZE(struct D3DBaseTexture, 0x14);
SIZE(struct D3DSurface, 0x18);
SIZE(D3DPIXELSHADERDEF, 0xf0);
SIZE(D3DPRESENT_PARAMETERS, 0x44);
SIZE(D3DSURFACE_DESC, 0x1c);
SIZE(D3DVIEWPORT8, 0x18);
SIZE(D3DGAMMARAMP, 0x300);

/* sound_device.h */
SIZE(WAVEFORMATEX, 0x12);
SIZE(XBOXADPCMWAVEFORMAT, 0x14);
SIZE(DSMIXBINVOLUMEPAIR, 8);
SIZE(DSMIXBINS, 8);
SIZE(DSBUFFERDESC, 0x18);
SIZE(DSSTREAMDESC, 0x18);
SIZE(DSCAPS, 0x10);
SIZE(DSVOICEPROPS, 0x5c);
PLACE(DSVOICEPROPS, dwMixBinCount, 0);
PLACE(DSVOICEPROPS, aMixBinVolumePairs, 4);
PLACE(DSVOICEPROPS, port_unused44, 0x44);
SIZE(DSFILTERDESC, 0x18);
SIZE(DSLFODESC, 0x18);
SIZE(DSENVELOPEDESC, 0x28);
SIZE(DSI3DL2BUFFER, 0x24);
SIZE(DSFX_HIGH_LEVEL_EFFECT_DESCRIPTION, 0x34);
SIZE(DSEFFECTIMAGELOC, 8);
SIZE(XMEDIAPACKET, 0x18);

/* system_files.h, system_memory.h, system_input.h, system_settings.h, xonline.h */
SIZE(WIN32_FIND_DATA, 0x140);
PLACE(WIN32_FIND_DATA, cFileName, 0x2c);
SIZE(WIN32_FILE_ATTRIBUTE_DATA, 0x24);
SIZE(XCALCSIG_SIGNATURE, 0x14);
SIZE(MEMORYSTATUS, 0x20);
SIZE(XINPUT_FEEDBACK, 0x46);
SIZE(XINPUT_STATE, 0x18);
SIZE(XDEVICE_PREALLOC_TYPE, 8);
SIZE(LAUNCH_DATA, 0xc00);
SIZE(LD_DOWNLOADER, 0xc00);

/* xtl_net.h */
SIZE(WSADATA, 0x190);
SIZE(fd_set, 0x104);
SIZE(XNADDR, 0x24);
PLACE(XNADDR, inaOnline, 4);
PLACE(XNADDR, wPortOnline, 8);
PLACE(XNADDR, abEnet, 0xa);
PLACE(XNADDR, abOnline, 0x10);
SIZE(XNKID, 8);
SIZE(XNKEY, 0x10);
SIZE(XNetStartupParams, 0xc);
SIZE(XNQOSINFO, 0x18);

/* xonline.h */
SIZE(XUID, 0xc);
SIZE(XONLINE_USER, 0x70);
SIZE(XONLINE_SERVICE_INFO, 0xc);
SIZE(XONLINE_FRIEND, 0x56);
PLACE(XONLINE_FRIEND, dwFriendState, 0x1c);
PLACE(XONLINE_FRIEND, gameinviteTime, 0x20);
PLACE(XONLINE_FRIEND, sessionID, 0x28);
PLACE(XONLINE_FRIEND, dwTitleID, 0x30);
PLACE(XONLINE_FRIEND, StateDataSize, 0x34);
PLACE(XONLINE_FRIEND, StateData, 0x35);
SIZE(XONLINE_GAMEINVITE_ANSWER_INFO, 0x30);
PLACE(XONLINE_GAMEINVITE_ANSWER_INFO, dwTitleID, 0x1c);
PLACE(XONLINE_GAMEINVITE_ANSWER_INFO, SessionID, 0x20);
PLACE(XONLINE_GAMEINVITE_ANSWER_INFO, GameInviteTime, 0x28);
PLACE(XONLINE_ACCEPTED_GAMEINVITE, InviteAcceptTime, 0x64);
SIZE(XONLINE_PRESENCE, 0x3d);
PLACE(XONLINE_PRESENCE, dwUserState, 0xc);
PLACE(XONLINE_PRESENCE, SessionID, 0x10);
SIZE(XONLINE_MUTELISTUSER, 0x10);
SIZE(XONLINE_MSG_SUMMARY, 0x40);
SIZE(XONLINE_TEAM_PROPERTIES, 0x688);
SIZE(XONLINE_TEAM, 0x6a2);
PLACE(XONLINE_TEAM, TeamProperties, 0xc);
SIZE(XONLINE_TEAM_MEMBER_PROPERTIES, 0x6a);
SIZE(XONLINE_TEAM_MEMBER, 0x92);
PLACE(XONLINE_TEAM_MEMBER, TeamMemberProperties, 0x1c);
SIZE(XONLINE_ATTRIBUTE_SPEC, 8);
PLACE(struct port_xonline_match_searchresult, SessionID, 4);
PLACE(struct port_xonline_match_searchresult, HostAddress, 0xc);
PLACE(struct port_xonline_match_searchresult, KeyExchangeKey, 0x30);
PLACE(struct port_xonline_match_searchresult, dwPublicOpen, 0x40);
PLACE(struct port_xonline_match_searchresult, dwNumAttributes, 0x50);
SIZE(XONLINE_STAT, 0x10);
PLACE(XONLINE_STAT, type, 4);
PLACE(XONLINE_STAT, lValue, 8);
SIZE(XONLINE_STAT_SPEC, 0x18);
SIZE(XONLINE_STAT_PROC, 0x88);
PLACE(XONLINE_STAT_PROC, Conditional.xuid, 8);
PLACE(XONLINE_STAT_PROC, Conditional.dwLeaderBoardID, 0x14);
PLACE(XONLINE_STAT_PROC, Conditional.bComparisonType, 0x18);
PLACE(XONLINE_STAT_PROC, Conditional.StatToCompare, 0x20);
PLACE(XONLINE_STAT_PROC, Update.xuid, 8);
PLACE(XONLINE_STAT_PROC, Update.dwConditionalIndex, 0x18);
PLACE(XONLINE_STAT_PROC, Update.dwNumStats, 0x1c);
PLACE(XONLINE_STAT_PROC, Update.pStats, 0x20);
SIZE(XONLINE_ARB_ID, 0x10);
PLACE(XONLINE_ARB_ID, qwRoundID, 8);
SIZE(XONLINE_FEEDBACK_PARAMS, 4);

/* xhv.h */
#ifdef __cplusplus
SIZE(XHV_RUNTIME_PARAMS, 0x24);
SIZE(XHV_VOICE_MASK, 0x10);
#endif
