/* The game's in-memory music decoder: the object that the game creates with its read callback, and the two
   methods it calls through the object's table. music.c does the reading and decoding. */
#include "music.h"
#include <stdlib.h>

struct decoder_methods;
struct XWmaFileMediaObject {
#ifdef __aarch64__
	DWORD methods, slots[5];
#else
    const struct decoder_methods *methods;
#endif
    struct sound_music *music;
};

/* Ends the music and frees the decoder. c_wma_codec::release_decoder calls this through slot 1 of the
   table and then removes its queued chunks and unlocks them in the sound cache. */
static void METHOD release(struct XWmaFileMediaObject *decoder)
{
    sound_music_end(decoder->music);
    free(decoder);
}

/* Reads decoded music into the output packet and reports the bytes written.
   Returns E_FAIL if there is an input packet, no output packet, or a size
   without a buffer. Otherwise returns S_OK, even at the end of the music.
   Request whole stereo frames of four bytes each so a short result means
   the chunk ends. c_wma_codec::get_packet checks the signed result and
   completed length. */
static HRESULT METHOD process(struct XWmaFileMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out)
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

PORT_MAC_SLOT(void, release, (struct XWmaFileMediaObject *decoder), (decoder))
PORT_MAC_SLOT(HRESULT, process, (struct XWmaFileMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out),
              (decoder, input, out))

#ifndef __aarch64__
struct decoder_methods {
    void *unused0;
    void (METHOD *release)(struct XWmaFileMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XWmaFileMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};
static const struct decoder_methods methods = {NULL, release, NULL, NULL, process};
#endif

/* Gives a new decoder the two methods that the game calls. */
static void set_methods(struct XWmaFileMediaObject *decoder)
{
#ifdef __aarch64__
    /* The game reads four bytes per slot. Make the table before
       publishing the object so another thread can call it at once. */
    decoder->methods = PORT_STORE(decoder->slots);
    decoder->slots[1] = PORT_STORE(PORT_CALL_SLOT(release));
    decoder->slots[4] = PORT_STORE(PORT_CALL_SLOT(process));
#else
    decoder->methods = &methods;
#endif
}

/* Creates a decoder that keeps the game's read callback and context.
   On success it fills FORMAT and returns the decoder through OUT.
   On failure it leaves OUT null if the caller supplies an output slot.
   It ignores YIELD_RATE, which the game always sets to 1.
   c_wma_codec::start passes an uninitialized format. The decoder supplies
   the same 44,100 Hz, 16-bit stereo PCM that sound_driver_get_stream_format
   sets for the downstream channel. */
ENTRY(WmaCreateInMemoryDecoderEx, 20);
void WINAPI WmaCreateInMemoryDecoderEx(port_wma_read_callback read, void *context, DWORD yield_rate,
                                       WAVEFORMATEX *format, PORT_ADDRESS(struct XWmaFileMediaObject *) *out)
{
    (void)yield_rate;
    if (!out)
        return;
    *out = PORT_STORE(NULL);
    if (!read || !format)
        return;
    struct XWmaFileMediaObject *decoder = calloc(1, sizeof(*decoder));
    if (!decoder)
        return;
    set_methods(decoder);
    decoder->music = sound_music_start(read, context);
    if (!decoder->music) {
        free(decoder);
        return;
    }
    enum { channels = 2, frame_bytes = channels * sizeof(int16_t) };
    *format = (WAVEFORMATEX){WAVE_FORMAT_PCM, channels, music_rate, music_rate * frame_bytes, frame_bytes, 16, 0};
    *out = PORT_STORE(decoder);
}
