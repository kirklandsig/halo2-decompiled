/* What lies in the first 4 GB of an ASUS_I001DB with Android 11, whose player reported that the game does not start
   (issue 2512). Both tests of the loan from the Java heap map stand-ins for these ranges.
   The game test skips a range if it contains the address of map_phone after adjustment to whole pages.

   The report went as far as 0x7150f000. The two ranges behind that are worked out from the public source of the runtime.
   The zygote's space follows the boot image. The main space follows both: the runtime reserves 1.5 GB for it when the phone
   starts, and there is no room for that in front of the boot image. An app then keeps twice its own largest heap of it,
   which is taken as 256 MB here. */
#ifndef PORT_REPORTED_PHONE_H
#define PORT_REPORTED_PHONE_H
#include <stddef.h>
#include <stdint.h>

#define PHONE_HEAP_NAME "dalvik-main space (region space)"
#define PHONE_LARGE_OBJECTS_NAME "dalvik-free list large object space"
#define PHONE_HEAP_START 0x77a00000ul
#define PHONE_HEAP_BYTES (512ul << 20)

static const struct phone_range { uintptr_t start; size_t size; const char *name; } reported_phone[] = {
	{0x10000, 0x30000000, PHONE_LARGE_OBJECTS_NAME},
	{0x30010000, 0x2000000, "jit-cache"},
	{0x32010000, 0x2000000, "jit-cache"},
	{0x34010000, 0x2000000, "jit-cache"},
	{0x36010000, 0x2000000, "jit-cache"},
	{0x70d76000, 0x28f000, "dalvik-/system/framework/boot.art"},
	{0x71005000, 0x5b000, "dalvik-/system/framework/boot.art"},
	{0x71060000, 0xcc000, "dalvik-/system/framework/boot.art"},
	{0x7112c000, 0x37000, "dalvik-/system/framework/boot.art"},
	{0x71163000, 0x44000, "dalvik-/system/framework/boot.art"},
	{0x711a7000, 0xf000, "dalvik-/system/framework/boot.art"},
	{0x711b6000, 0x80000, "dalvik-/system/framework/boot.art"},
	{0x71236000, 0x273000, "dalvik-/system/framework/boot.art"},
	{0x714a9000, 0x1000, "dalvik-/system/framework/boot.art"},
	{0x714aa000, 0x2000, "dalvik-/system/framework/boot.art"},
	{0x714ac000, 0x1000, "dalvik-/system/framework/boot.art"},
	{0x714ad000, 0x1000, "dalvik-/system/framework/boot.art"},
	{0x714ae000, 0x10000, "dalvik-/system/framework/boot.art"},
	{0x714be000, 0x51000, "dalvik-/system/framework/boot.art"},
	{0x73a00000, 0x4000000, "dalvik-zygote space"},
	{PHONE_HEAP_START, PHONE_HEAP_BYTES, PHONE_HEAP_NAME}
};
#endif
