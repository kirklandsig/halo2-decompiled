/* port/runtime/windows/start_image.h: what the image itself holds for its start (start.c), with no code of its own: the
   marks around the C++ initializers, the directory of the thread-local variables, the manifest and a build's details. */
#ifndef PORT_WINDOWS_START_IMAGE_H
#define PORT_WINDOWS_START_IMAGE_H

/* ---- the C++ initializers: the two markers. The compiler puts a pointer to
   each initializer in a section whose name begins with .CRT$XC, and the
   linker sorts those sections by the text after the $. So the two null
   pointers below stand before and after all of them, and start.c calls what
   lies between ---- */

typedef void (__cdecl *port_initializer)(void);
#pragma section(".CRT$XCA", read)
#pragma section(".CRT$XCZ", read)
__declspec(allocate(".CRT$XCA")) __attribute__((used))
static const port_initializer port_first_initializer = 0;
__declspec(allocate(".CRT$XCZ")) __attribute__((used))
static const port_initializer port_last_initializer = 0;

/* ---- thread-local variables: what the static part of
   Microsoft's C library defines for them. The compiler puts the
   variables' initial values in .tls$; the linker sorts the .tls sections
   by the text after the $, so the two bytes below stand before and after
   them ---- */

/* the index the system gives the image's thread-local block; the
   compiler's code reads it at every access */
unsigned long _tls_index = 0;

#pragma section(".tls", read, write)
#pragma section(".tls$ZZZ", read, write)
__declspec(allocate(".tls")) char _tls_start = 0;
__declspec(allocate(".tls$ZZZ")) char _tls_end = 0;

/* the thread-local callbacks, including start_watch.h's, between two
   null markers (the list the directory gives starts after the first and
   ends at the second) */
typedef void (__stdcall *port_tls_callback)(void *image, unsigned long reason, void *reserved);
#pragma section(".CRT$XLA", read)
#pragma section(".CRT$XLZ", read)
__declspec(allocate(".CRT$XLA")) __attribute__((used))
const port_tls_callback __xl_a = 0;
__declspec(allocate(".CRT$XLZ")) __attribute__((used))
const port_tls_callback __xl_z = 0;

/* the image's thread-local directory (IMAGE_TLS_DIRECTORY32), which the
   linker finds by this name: the initial values' first and last
   addresses, the index's, the callbacks', the zero fill's size (none: the
   values' section holds every byte) and the alignment (the linker's to
   fill in) */
#pragma section(".rdata$T", read)
__declspec(allocate(".rdata$T")) __attribute__((used))
const struct
{
	const char *start, *end;
	unsigned long *index;
	const port_tls_callback *callbacks;
	unsigned long zero_fill, characteristics;
} _tls_used = { &_tls_start, &_tls_end, &_tls_index, &__xl_a + 1, 0, 0 };

/* where a thread's information block holds its array of thread-local
   blocks: a number, not a variable (the compiler's code reads %fs at it) */
__asm__(".globl __tls_array\n.set __tls_array, 0x2c\n");

/* ---- The manifest asks Windows to run the program with the caller's
   privileges, use UTF-8 and allow long paths. It requests no special
   access to the user interface.

   With PORT_START_CONTROLS, for a program with buttons and lists
   (settings_window.py), it also asks for the present look of Windows's
   controls and says that the program minds the display's scale itself.

   The program's own manifest has resource type 24 and name 1. A build
   with a name (port/link.py) puts its version details first, as resource
   type 16. They come from PORT_VERSION_FILE (port/link/version_resource.py).
   Before both stands the icon (port/link/app_icon.py): each image as type 3
   under its number, and the list of them as type 14 with name 1.
   PORT_ICON_FILES is the start of their files' names, PORT_ICON_NUMBERS
   the images' numbers and PORT_ICON_COUNT how many there are.
   The linker takes resources from only one object, so all go here.

   Follow the resource tree by type, name and language (1033). Each
   directory has a 16-byte header. Its last .short counts the numbered
   entries that follow. Each entry takes 8 bytes. The first word gives
   the number. The second gives an offset from the start of the tree.
   Its top bit is set for another directory and clear for a data entry.

   A data entry gives the address relative to the image base, the size
   in bytes, the code page and a zero. The linker puts .rsrc$01 before
   .rsrc$02 and records the tree's location in the image header. ---- */

__asm__(
	".section .rsrc$01,\"dr\"\n"
	".p2align 2\n"
	"Lresource_tree:\n"
	".long 0, 0, 0\n"
	".set Lresource_types, 1\n"
#ifdef PORT_VERSION_FILE
	".set Lresource_types, Lresource_types + 1\n"
#endif
#ifdef PORT_ICON_FILES
	".set Lresource_types, Lresource_types + 2\n"
#endif
	".short 0, Lresource_types\n"
#ifdef PORT_ICON_FILES
	".long 3, 0x80000000 + Licon_names - Lresource_tree\n"
	".long 14, 0x80000000 + Licon_list_names - Lresource_tree\n"
#endif
#ifdef PORT_VERSION_FILE
	".long 16, 0x80000000 + Lversion_names - Lresource_tree\n"
#endif
	".long 24, 0x80000000 + Lmanifest_names - Lresource_tree\n"
#ifdef PORT_ICON_FILES
	"Licon_names:\n"
	".long 0, 0, 0\n.short 0, " PORT_ICON_COUNT "\n"
	".irp image, " PORT_ICON_NUMBERS "\n"
	".long \\image, 0x80000000 + Licon_languages_\\image - Lresource_tree\n"
	".endr\n"
	".irp image, " PORT_ICON_NUMBERS "\n"
	"Licon_languages_\\image:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1033, Licon_data_\\image - Lresource_tree\n"
	"Licon_data_\\image:\n"
	".rva port_icon_\\image\n"
	".long port_icon_end_\\image - port_icon_\\image, 0, 0\n"
	".endr\n"
	"Licon_list_names:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1, 0x80000000 + Licon_list_languages - Lresource_tree\n"
	"Licon_list_languages:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1033, Licon_list_data - Lresource_tree\n"
	"Licon_list_data:\n"
	".rva port_icon_list\n"
	".long port_icon_list_end - port_icon_list, 0, 0\n"
#endif
#ifdef PORT_VERSION_FILE
	"Lversion_names:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1, 0x80000000 + Lversion_languages - Lresource_tree\n"
	"Lversion_languages:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1033, Lversion_data - Lresource_tree\n"
	"Lversion_data:\n"
	".rva port_version_details\n"
	".long port_version_end - port_version_details, 0, 0\n"
#endif
	"Lmanifest_names:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1, 0x80000000 + Lmanifest_languages - Lresource_tree\n"
	"Lmanifest_languages:\n"
	".long 0, 0, 0\n.short 0, 1\n"
	".long 1033, Lmanifest_data - Lresource_tree\n"
	"Lmanifest_data:\n"
	".rva port_manifest_text\n"
	".long port_manifest_end - port_manifest_text, 0, 0\n"
	".section .rsrc$02,\"dr\"\n"
	".p2align 2\n"
#ifdef PORT_ICON_FILES
	".irp image, " PORT_ICON_NUMBERS "\n"
	"port_icon_\\image:\n"
	".incbin \"" PORT_ICON_FILES "\\image\"\n"
	"port_icon_end_\\image:\n"
	".p2align 2\n"
	".endr\n"
	"port_icon_list:\n"
	".incbin \"" PORT_ICON_FILES "list\"\n"
	"port_icon_list_end:\n"
	".p2align 2\n"
#endif
#ifdef PORT_VERSION_FILE
	"port_version_details:\n"
	".incbin \"" PORT_VERSION_FILE "\"\n"
	"port_version_end:\n"
	".p2align 2\n"
#endif
	"port_manifest_text:\n"
	".ascii \"<?xml version='1.0' encoding='UTF-8' standalone='yes'?>\\n\"\n"
	".ascii \"<assembly xmlns='urn:schemas-microsoft-com:asm.v1' manifestVersion='1.0'>\\n\"\n"
	".ascii \"<trustInfo xmlns='urn:schemas-microsoft-com:asm.v3'><security><requestedPrivileges>\"\n"
	".ascii \"<requestedExecutionLevel level='asInvoker' uiAccess='false'/>\"\n"
	".ascii \"</requestedPrivileges></security></trustInfo>\\n\"\n"
	".ascii \"<application xmlns='urn:schemas-microsoft-com:asm.v3'><windowsSettings>\"\n"
	".ascii \"<activeCodePage xmlns='http://schemas.microsoft.com/SMI/2019/WindowsSettings'>UTF-8</activeCodePage>\"\n"
	".ascii \"<longPathAware xmlns='http://schemas.microsoft.com/SMI/2016/WindowsSettings'>true</longPathAware>\"\n"
#ifdef PORT_START_CONTROLS
	".ascii \"<dpiAware xmlns='http://schemas.microsoft.com/SMI/2005/WindowsSettings'>true</dpiAware>\"\n"
	".ascii \"</windowsSettings></application>\\n<dependency><dependentAssembly><assemblyIdentity type='win32' \"\n"
	".ascii \"name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' \"\n"
	".ascii \"publicKeyToken='6595b64144ccf1df' language='*'/></dependentAssembly></dependency>\\n</assembly>\\n\"\n"
#else
	".ascii \"</windowsSettings></application>\\n</assembly>\\n\"\n"
#endif
	"port_manifest_end:\n"
	".p2align 2\n"
	".text\n");

#endif
