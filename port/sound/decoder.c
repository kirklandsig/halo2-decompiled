/* The game's in-memory music decoder: its callback and two method slots over music.c. */
#include "music.h"
#include <stdlib.h>

struct decoder_methods;
struct XMediaObject {
    const struct decoder_methods *methods;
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
    if (input || !out || (!out->pvBuffer && out->dwMaxSize))
        return E_FAIL;
    DWORD size = sound_music_read(decoder->music, out->pvBuffer, out->dwMaxSize);
    if (out->pdwCompletedSize)
        *out->pdwCompletedSize = size;
    if (out->pdwStatus)
        *out->pdwStatus = XMEDIAPACKET_STATUS_SUCCESS;
    return S_OK;
}

struct decoder_methods {
    void *unused0;
    void (METHOD *release)(struct XMediaObject *);
    void *unused2, *unused3;
    HRESULT (METHOD *process)(struct XMediaObject *, XMEDIAPACKET *, XMEDIAPACKET *);
};
static const struct decoder_methods methods = {NULL, release, NULL, NULL, process};

/* c_wma_codec::start passes an uninitialized output format. sound_driver_get_stream_format
   configures the downstream channel for stereo 44100 Hz, 16-bit PCM. */
ENTRY(WmaCreateInMemoryDecoder, 20);
void WINAPI WmaCreateInMemoryDecoder(port_wma_read_callback read, void *context, DWORD value,
                                     WAVEFORMATEX *format, struct XMediaObject **out)
{
    if (!out)
        return;
    *out = NULL;
    if (!read || !format)
        return;
    struct XMediaObject *decoder = calloc(1, sizeof(*decoder));
    if (!decoder)
        return;
    decoder->methods = &methods;
    decoder->music = sound_music_start(read, context);
    if (!decoder->music) {
        free(decoder);
        return;
    }
    *format = (WAVEFORMATEX){WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    *out = decoder;
}
