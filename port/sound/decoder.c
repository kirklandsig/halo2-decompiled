/* In-memory silent decoder with the game's callback and two method slots. */
#include "state.h"
#include <stdlib.h>

struct decoder_methods;
struct XMediaObject {
    const struct decoder_methods *methods;
    port_wma_read_callback read;
    void *context;
    DWORD offset;
    int eof;
};

/* c_wma_codec::release_decoder drops the object from slot 1 and then frees its chunks. */
static void METHOD release(struct XMediaObject *decoder)
{
    free(decoder);
}

/* c_wma_codec::get_packet requests up to its remaining 0x10000 bytes and
   tests the signed result and completed length. A short result ends a chunk. */
static HRESULT METHOD process(struct XMediaObject *decoder, XMEDIAPACKET *input, XMEDIAPACKET *out)
{
    if (input || !out || (!out->pvBuffer && out->dwMaxSize))
        return E_FAIL;
    DWORD size = 0;
    if (!decoder->eof && out->dwMaxSize) {
        void *source = NULL;
        DWORD read = decoder->read(decoder->context, decoder->offset, out->dwMaxSize, &source);
        if (source && read) {
            if (read > out->dwMaxSize)
                read = out->dwMaxSize;
            decoder->offset += read;
            size = out->dwMaxSize;
            memset(out->pvBuffer, 0, size);
        }
        decoder->eof = !source || read < out->dwMaxSize;
    }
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

/* c_wma_codec::start passes an uninitialized output format. function_21e410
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
    decoder->read = read;
    decoder->context = context;
    *format = (WAVEFORMATEX){WAVE_FORMAT_PCM, 2, 44100, 176400, 4, 16, 0};
    *out = decoder;
}
