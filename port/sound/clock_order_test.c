/* A clock update can span two word writes. A read must wait for both.
   The clock test needs x86_64 for its host sound stubs.
   clang -O1 -fms-extensions -Iport/platform -Wno-ignored-attributes -ffunction-sections \
     -Wl,--gc-sections port/sound/clock_order_test.c -o build/clock-order && build/clock-order */
#define main clock_tests
#include "clock_test.c"
#undef main
#include "../window/window_test_search.h"

struct IDirectSound sound_device;
static int writing, locked;
static const uint64_t before = UINT32_MAX, after = UINT32_MAX + 1ULL;

/* Allow a writer holding the mixer lock to finish before granting it. */
void sound_lock_without_mixing(void)
{
    if (writing)
        sound_device.frame = after;
    writing = 0;
    locked = 1;
}

/* Return the mixer lock to the simulated clock thread. */
void sound_unlock(void)
{
    locked = 0;
}

/* Model the carry when the low word wraps. Call the test driver's own reader. */
static const char *replay(struct path path, unsigned *key)
{
    sound_device.frame = before;
    writing = locked = 0;
    for (int i = 0; i < path.length; ++i) {
        switch (path.steps[i]) {
        case 0:
            if (sound_device.frame == before) {
                writing = 1;
                sound_device.frame = 0;
            }
            break;
        case 1:
            if (writing)
                sound_device.frame = after;
            writing = 0;
            break;
        case 2: {
            uint64_t frame = device_frame();
            if (writing || locked || frame != sound_device.frame)
                return "incomplete frame or lock held";
            break;
        }
        }
    }
    *key = writing + 2 * (sound_device.frame == after);
    return NULL;
}

/* Search updates and reads through four steps, shortest first. */
int main(void)
{
    const char *names[] = {"low", "high", "read"};
    return search(names, 3, 4, replay);
}
