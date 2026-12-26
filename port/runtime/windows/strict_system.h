/* port/runtime/windows/strict_system.h redirects selected system calls
   to strict_system.c to test Windows behaviour that Wine does not show.

   port/runtime/test.py --windows uses clang's -include to put this header
   before the host layer and places_windows.c in selected test builds.
   The game never includes it. */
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
