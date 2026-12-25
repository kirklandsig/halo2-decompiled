/* The game's in-memory music decoder: its callback and two method slots over music.c. */
#include "music.h"
#include <stdlib.h>
#ifdef __APPLE__
#include "../macos/sound/game_calls.h"
#endif

struct decoder_methods;
struct XMediaObject {
#ifdef __aarch64__
	DWORD methods, slots[5];
#else
    const struct decoder_methods *methods;
#endif
    struct sound_music *music;
};

/* c_wma_codec::release_decoder drops the object from slot 1 and then frees its chunks. */
static void METHOD release(struct XMediaObject *decoder)
{
    sound_music_end(decoder->music);
    free(decoder);
}

/* c_wma_codec::get_packet requests up to its remaining 0x10000 bytes and
   tests the signed result and completed length. A short result ends a chunk. */
static HRESULT METHOD process(struct XMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out)
{
    if (input || !out || (!PORT_LOAD(LPVOID, out->pvBuffer) && out->dwMaxSize))
        return E_FAIL;
    DWORD size = sound_music_read(decoder->music, PORT_LOAD(LPVOID, out->pvBuffer), out->dwMaxSize);
    if (PORT_LOAD(DWORD *, out->pdwCompletedSize))
        *PORT_LOAD(DWORD *, out->pdwCompletedSize) = size;
    if (PORT_LOAD(DWORD *, out->pdwStatus))
        *PORT_LOAD(DWORD *, out->pdwStatus) = XMEDIAPACKET_STATUS_SUCCESS;
    return S_OK;
}

#if defined(__APPLE__) && defined(__aarch64__)
PORT_MAC_SLOT(void, release, (struct XMediaObject *decoder), (decoder))
PORT_MAC_SLOT(HRESULT, process, (struct XMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out),
              (decoder, input, out))
#endif

#ifndef __aarch64__
struct decoder_methods {
    void *unused0;
    void (METHOD *release)(struct XMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};
static const struct decoder_methods methods = {NULL, release, NULL, NULL, process};
#endif

/* c_wma_codec::start passes an uninitialized output format. sound_driver_get_stream_format
   configures the downstream channel for stereo 44100 Hz, 16-bit PCM. */
ENTRY(WmaCreateInMemoryDecoder, 20);
void WINAPI WmaCreateInMemoryDecoder(port_wma_read_callback read, void *context, DWORD value,
                                     WAVEFORMATEX *format, PORT_ADDRESS(struct XMediaObject *) *out)
{
    if (!out)
        return;
    *out = PORT_STORE(NULL);
    if (!read || !format)
        return;
    struct XMediaObject *decoder = calloc(1, sizeof(*decoder));
    if (!decoder)
        return;
#if defined(__APPLE__) && defined(__aarch64__)
    decoder->methods = PORT_STORE(decoder->slots);
    decoder->slots[1] = PORT_STORE(release_slot);
    decoder->slots[4] = PORT_STORE(process_slot);
#elif defined(__aarch64__)
	/* The game reads four bytes per slot. Make the table before
	   publishing the object so another thread can call it at once. */
	decoder->methods = PORT_STORE(decoder->slots);
	decoder->slots[1] = PORT_STORE(release);
	decoder->slots[4] = PORT_STORE(process);
#else
    decoder->methods = &methods;
#endif
    decoder->music = sound_music_start(read, context);
    if (!decoder->music) {
        free(decoder);
        return;
    }
    *format = (WAVEFORMATEX){WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    *out = PORT_STORE(decoder);
}
