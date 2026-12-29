/* Tests the game's in-memory music decoder (decoder.c): the format it reports, what it asks of the game's
   read callback, silence within the packet for input that is no music, the end of the input, and the
   release. */
#include "checks.h"

struct source {
    BYTE bytes[19];
    DWORD offsets[4], requests[4], calls;
};

static DWORD CALLBACK read_source(void *context, DWORD offset, DWORD count, void **data)
{
    source *src = (source *)context;
    if (src->calls < 4) {
        src->offsets[src->calls] = offset;
        src->requests[src->calls++] = count;
    }
    DWORD left = offset <= sizeof(src->bytes) ? sizeof(src->bytes) - offset : 0;
    *data = left ? src->bytes + offset : NULL;
    return left < count ? left : count;
}

int main()
{
    source src = {};
    memset(src.bytes, 0x51, sizeof(src.bytes));
    WAVEFORMATEX format;
    memset(&format, 0xfd, sizeof(format));
    XWmaFileMediaObject *decoder = NULL;
    WmaCreateInMemoryDecoderEx(read_source, &src, PORT_WMA_YIELD_RATE, &format, &decoder);
    CHECK(WmaCreateInMemoryDecoderEx, decoder && format.wFormatTag == WAVE_FORMAT_PCM &&
          format.nChannels == 2 && format.nSamplesPerSec == 44100 && format.nAvgBytesPerSec == 176400 &&
          format.nBlockAlign == 4 && format.wBitsPerSample == 16 && format.cbSize == 0);
    if (!decoder) return finish();
    BYTE samples[18];
    DWORD done, state;
    XMEDIAPACKET p = {samples + 1, 16, &done, &state, NULL, NULL};
    for (int i = 0; i < 2; ++i) {
        memset(samples, 0xaa, sizeof(samples));
        done = ~0ul;
        state = XMEDIAPACKET_STATUS_PENDING;
        HRESULT hr = decoder->Process(NULL, &p);
        bool silent = samples[0] == 0xaa && samples[17] == 0xaa;
        for (int j = 1; j <= 16; ++j)
            silent = silent && !samples[j];
        CHECK(decoder.Process, SUCCEEDED(hr) && done == 16 && state == XMEDIAPACKET_STATUS_SUCCESS && silent);
    }
    /* music.c reads the first 16 bytes to identify the container.
       It does not recognize this input, so it starts again at offset zero
       and returns silence. It pads the last three bytes to a full packet. */
    CHECK(decoder.Process, src.calls == 3 && src.offsets[0] == 0 && src.offsets[1] == 0 && src.offsets[2] == 16 &&
          src.requests[0] == 16 && src.requests[1] == 16 && src.requests[2] == 16);
    memset(samples, 0xa5, sizeof(samples));
    p.pdwStatus = NULL;
    CHECK(decoder.Process, SUCCEEDED(decoder->Process(NULL, &p)) && done == 0 && samples[1] == 0xa5);
    CHECK(decoder.Process, FAILED(decoder->Process(NULL, NULL)));
    test_watch_free(decoder);
    decoder->Release();
    CHECK(decoder.Release, test_freed() == 1);
    return finish();
}
