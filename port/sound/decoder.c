/* The game's in-memory music decoder: its callback and two method slots over music.c. */
#include "music.h"
#include <stdlib.h>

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

/* Reads decoded music into the output packet and reports the bytes written.
   Request whole stereo frames of four bytes each so a short result means
   the chunk ends. c_wma_codec::get_packet checks the signed result and
   completed length. */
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

PORT_MAC_SLOT(void, release, (struct XMediaObject *decoder), (decoder))
PORT_MAC_SLOT(HRESULT, process, (struct XMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out),
              (decoder, input, out))

#ifndef __aarch64__
struct decoder_methods {
    void *unused0;
    void (METHOD *release)(struct XMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};
static const struct decoder_methods methods = {NULL, release, NULL, NULL, process};
#endif

/* Creates a decoder that keeps the game's read callback and context.
   On success it fills FORMAT and returns the decoder through OUT.
   On failure it leaves OUT null if the caller supplies an output slot.
   c_wma_codec::start passes an uninitialized format. The decoder supplies
   the same 44,100 Hz, 16-bit stereo PCM that sound_driver_get_stream_format
   sets for the downstream channel. */
ENTRY(WmaCreateInMemoryDecoder, 20);
void WINAPI WmaCreateInMemoryDecoder(port_wma_read_callback read, void *context, DWORD decoder_option,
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
#ifdef __aarch64__
    /* The game reads four bytes per slot. Make the table before
       publishing the object so another thread can call it at once. */
    decoder->methods = PORT_STORE(decoder->slots);
    decoder->slots[1] = PORT_STORE(PORT_CALL_SLOT(release));
    decoder->slots[4] = PORT_STORE(PORT_CALL_SLOT(process));
#else
    decoder->methods = &methods;
#endif
    decoder->music = sound_music_start(read, context);
    if (!decoder->music) {
        free(decoder);
        return;
    }
    enum { channels = 2, frame_bytes = channels * sizeof(int16_t) };
    *format = (WAVEFORMATEX){WAVE_FORMAT_PCM, channels, music_rate, music_rate * frame_bytes, frame_bytes, 16, 0};
    *out = PORT_STORE(decoder);
}
