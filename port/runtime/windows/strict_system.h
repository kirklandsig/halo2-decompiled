/* port/runtime/windows/strict_system.h: put in front of the host layer's
   files (and of places_windows.c, for places_test.cpp)
   (clang's -include) for one more build of the host layer's test, it sends
   the layer's calls on files, its calls that ask for memory at an address
   or let a new process go,
   its sleeps and its timed waits, its lines in the text window, the
   system's language and the calls it looks up through strict_system.c, which adds what
   Windows does by its documents and Wine does not. The program itself
   never uses it: port/runtime/test.py --windows does. */
#ifndef PORT_STRICT_SYSTEM_H
#define PORT_STRICT_SYSTEM_H

#define AcquireSRWLockShared port_strict_AcquireSRWLockShared
#define CreateFileW port_strict_CreateFileW
#define DeleteFileW port_strict_DeleteFileW
#define MoveFileExW port_strict_MoveFileExW
#define CreateDirectoryW port_strict_CreateDirectoryW
#define RemoveDirectoryW port_strict_RemoveDirectoryW
#define GetFileAttributesExW port_strict_GetFileAttributesExW
#define GetDiskFreeSpaceExW port_strict_GetDiskFreeSpaceExW
#define GetVolumeInformationByHandleW port_strict_GetVolumeInformationByHandleW
#define SetFileInformationByHandle port_strict_SetFileInformationByHandle
#define VirtualAllocEx port_strict_VirtualAllocEx
#define ResumeThread port_strict_ResumeThread
#define GetStartupInfoW port_strict_GetStartupInfoW
#define CreateProcessW port_strict_CreateProcessW
#define AssignProcessToJobObject port_strict_AssignProcessToJobObject
#define SetProcessShutdownParameters port_strict_SetProcessShutdownParameters
#define MapViewOfFileEx port_strict_MapViewOfFileEx
#define SleepConditionVariableSRW port_strict_SleepConditionVariableSRW
#define SleepEx port_strict_SleepEx
#define WriteConsoleW port_strict_WriteConsoleW
#define GetUserDefaultUILanguage port_strict_GetUserDefaultUILanguage
#define GetProcAddress port_strict_GetProcAddress
#define _wfindfirst64 port_strict_wfindfirst64
#define _write port_strict_write

#endif
