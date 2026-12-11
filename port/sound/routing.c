/* Convert the game's ordered bin sends and live input buffers into stereo gains. */
#include "state.h"
#include <math.h>

static double level(LONG volume)
{
    if (volume <= -6400) return 0;
    if (volume >= 0) return 1;
    return pow(10, volume / 2000.0);
}

static double headroom(DWORD bits)
{
    return 1.0 / (1u << (bits < 7 ? bits : 7));
}

static struct sound_pair spatial_gains(const struct source_settings *source)
{
    const struct listener_settings *ear = &sound_device.listener;
    double x = (double)source->position.x - ear->position.x;
    double y = (double)source->position.y - ear->position.y;
    double z = (double)source->position.z - ear->position.z;
    double distance = sqrt(x * x + y * y + z * z);
    /* The game has already converted both vectors to the same Y-up frame. */
    double rx = (double)ear->up.y * ear->forward.z - (double)ear->up.z * ear->forward.y;
    double ry = (double)ear->up.z * ear->forward.x - (double)ear->up.x * ear->forward.z;
    double rz = (double)ear->up.x * ear->forward.y - (double)ear->up.y * ear->forward.x;
    double width = sqrt(rx * rx + ry * ry + rz * rz);
    double lateral = width > 0 ? (rx * x + ry * y + rz * z) / width : x;
    double pan = distance > 0 && isfinite(lateral) ? lateral / distance : 0;
    pan = fmax(-1, fmin(pan, 1));

    double near = fmax(0.001, source->minimum);
    double far = source->maximum;
    double rolloff = source->own_rolloff ? source->rolloff : ear->rolloff;
    double gain = 1;
    if (distance > near && rolloff > 0) {
        gain = near / (near + rolloff * (distance - near));
        /* The game's distance helper tapers its inverse-distance gain to zero. */
        if (far > 0)
            gain *= distance < far ? (far - distance) / (far - near) : 0;
    }
    return (struct sound_pair){gain * sqrt((1 - pan) / 2), gain * sqrt((1 + pan) / 2)};
}

static struct sound_matrix routes(const struct voice_settings *voice, unsigned channels,
                                  LPDIRECTSOUNDBUFFER source, LPDIRECTSOUNDBUFFER output, DWORD visited);

static struct sound_pair fold(DWORD bin, LPDIRECTSOUNDBUFFER output, DWORD visited)
{
    const double surround = 0.7071067811865475;
    struct sound_pair result = {0, 0};
    if (bin >= 32 || (visited & (1u << bin)))
        return result;
    visited |= 1u << bin;
    switch (bin) {
    case 0: case 6: return (struct sound_pair){1, 0};
    case 1: case 7: return (struct sound_pair){0, 1};
    case 2: return (struct sound_pair){surround, surround};
    case 3: case 10: case 14: return (struct sound_pair){0.5, 0.5};
    case 4: case 8: return (struct sound_pair){surround, 0};
    case 5: case 9: return (struct sound_pair){0, surround};
    case 31:
        if (output && !output->paused)
            return routes(&output->voice, 1, output, NULL, visited).channel[0];
        break;
    default:
        /* The driver starts one or more input buffers on a numbered send.
           Their current routes, gains and transport determine its dry return. */
        for (LPDIRECTSOUNDBUFFER b = sound_device.buffers; b; b = b->next) {
            if (b->input_bin == bin && (b->flags & (DSBCAPS_FXIN | DSBCAPS_FXIN2)) &&
                b->playing && !b->paused) {
                struct sound_pair bus = routes(&b->voice, 1, b, NULL, visited).channel[0];
                result.left += bus.left;
                result.right += bus.right;
            }
        }
    }
    return result;
}

static struct sound_matrix routes(const struct voice_settings *voice, unsigned channels,
                                  LPDIRECTSOUNDBUFFER source, LPDIRECTSOUNDBUFFER output, DWORD visited)
{
    struct sound_matrix matrix = {0};
    double gain = level(voice->volume) * headroom(voice->headroom);
    if (!gain)
        return matrix;
    if (!voice->routed && output) {
        struct sound_pair bus = fold(31, output, visited);
        double send = gain * headroom(sound_device.headroom[31]) / channels;
        for (unsigned ch = 0; ch < channels; ++ch)
            matrix.channel[ch] = (struct sound_pair){bus.left * send, bus.right * send};
    } else {
        /* An omitted list plays straight ahead. An explicitly empty list has no sends. */
        unsigned count = voice->routed ? voice->count : 2;
        for (unsigned i = 0; i < count; ++i) {
            DWORD bin = voice->routed ? voice->pairs[i].dwMixBin : i;
            if (bin >= 32)
                continue;
            double send = gain * headroom(sound_device.headroom[bin]);
            if (voice->routed)
                send *= level(voice->pairs[i].lVolume);
            if (send) {
                struct sound_pair bus = fold(bin, output, visited);
                matrix.channel[i % channels].left += send * bus.left;
                matrix.channel[i % channels].right += send * bus.right;
            }
        }
    }
    if (source && (source->flags & DSBCAPS_CTRL3D)) {
        struct sound_pair pan = spatial_gains(&source->spatial);
        for (unsigned ch = 0; ch < channels; ++ch) {
            matrix.channel[ch].left *= pan.left;
            matrix.channel[ch].right *= pan.right;
        }
    }
    return matrix;
}

struct sound_matrix sound_routing(const struct voice_settings *voice, unsigned channels,
                                  LPDIRECTSOUNDBUFFER source, LPDIRECTSOUNDBUFFER output)
{
    return routes(voice, channels, source, output, 0);
}
