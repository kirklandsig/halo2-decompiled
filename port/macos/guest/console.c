/* port/macos/guest/console.c: console calls whose answers are fixed, inside the image. The values are those
   port/runtime/console.c gives with no settings: English, 60 Hz, North America, started from nothing, offline. Names
   and argument counts are the game's own (the image's 64-bit ARM has one calling convention). */
typedef unsigned int DWORD;

DWORD XGetLanguage(void) { return 1; }
DWORD XGetVideoStandard(void) { return 1; }
DWORD XGetVideoFlags(void) { return 0; }
DWORD XGetGameRegion(void) { return 1; }
DWORD XGetAutoLogonFlag(void) { return 0; }
/* no launch data: ERROR_NOT_FOUND */
DWORD XGetLaunchInfo(DWORD *type, void *data) { (void)type; (void)data; return 1168; }
/* the console's kernel saves the float registers around a callback; a 64-bit ARM function keeps its own */
DWORD XSaveFloatingPointStateForDpc(void) { return 0; }
DWORD XRestoreFloatingPointStateForDpc(void) { return 0; }
void XInitDevices(DWORD count, void *types) { (void)count; (void)types; }
void OutputDebugStringA(const char *text) { (void)text; }
