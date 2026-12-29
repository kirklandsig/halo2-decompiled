/* port/macos/sound/coreaudio.c plays sound through an Audio Queue on the
   Mac's default output device. Start at sound_coreaudio_speakers for the
   channel choice and sound_coreaudio_open for the queue and its buffers.
   play fills and submits a buffer. done makes it available again.
   port/sound/host_output.c owns the waiting sound and the thread that
   hands it on. That thread makes every call here except done().
   Both frameworks load at run time, as the other outputs' libraries do.
   HALO2_PORT_SOUND_COREAUDIO_LIBRARY names one library with the same
   calls (coreaudio_stand_in.c). */
#include "coreaudio.h"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Ten blocks of 10 ms: host_output.h's reserve. */
enum { block_count = sound_host_reserve / sound_host_period };
/* A block that does not come back this long means the device is lost. */
enum { patience_ms = 1000, wait_interval_ms = 10 };

static struct {
    __typeof__(&AudioQueueNewOutput) make;
    __typeof__(&AudioQueueAllocateBuffer) allocate;
    __typeof__(&AudioQueueEnqueueBuffer) enqueue;
    __typeof__(&AudioQueueSetProperty) set;
    __typeof__(&AudioQueueStart) start;
    __typeof__(&AudioQueuePause) pause;
    __typeof__(&AudioQueueFlush) flush;
    __typeof__(&AudioQueueStop) stop;
    __typeof__(&AudioQueueDispose) dispose;
    __typeof__(&AudioObjectGetPropertyData) get;
    __typeof__(&AudioObjectGetPropertyDataSize) size;
} calls;

/* 1 when every call is there; tried once */
static int load(void)
{
    static const struct { void *call; const char *name; int core; } names[] = {
        {&calls.make, "AudioQueueNewOutput", 0}, {&calls.allocate, "AudioQueueAllocateBuffer", 0},
        {&calls.enqueue, "AudioQueueEnqueueBuffer", 0}, {&calls.set, "AudioQueueSetProperty", 0},
        {&calls.start, "AudioQueueStart", 0}, {&calls.pause, "AudioQueuePause", 0},
        {&calls.flush, "AudioQueueFlush", 0}, {&calls.stop, "AudioQueueStop", 0},
        {&calls.dispose, "AudioQueueDispose", 0}, {&calls.get, "AudioObjectGetPropertyData", 1},
        {&calls.size, "AudioObjectGetPropertyDataSize", 1},
    };
    static int loaded; /* -1: it failed */
    if (loaded)
        return loaded > 0;
    const char *path = getenv("HALO2_PORT_SOUND_COREAUDIO_LIBRARY");
    int named = path && *path;
#ifdef PORT_COREAUDIO_STAND_IN /* a test build: the real frameworks are not even named in it */
    const char *toolbox_path = PORT_COREAUDIO_STAND_IN, *core_path = PORT_COREAUDIO_STAND_IN;
#else
    const char *toolbox_path = "/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox",
               *core_path = "/System/Library/Frameworks/CoreAudio.framework/CoreAudio";
#endif
    void *toolbox = dlopen(named ? path : toolbox_path, RTLD_NOW | RTLD_LOCAL);
    void *core = dlopen(named ? path : core_path, RTLD_NOW | RTLD_LOCAL);
    loaded = -1;
    if (!toolbox || !core)
        return 0;
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        void *found = dlsym(names[i].core ? core : toolbox, names[i].name);
        if (!found)
            return 0;
        memcpy(names[i].call, &found, sizeof(found));
    }
    loaded = 1;
    return 1;
}

static OSStatus property(AudioObjectID object, AudioObjectPropertySelector selector, AudioObjectPropertyScope scope,
                         UInt32 *size, void *out)
{
    AudioObjectPropertyAddress address = {selector, scope, 0 /* the main element */};
    return calls.get(object, &address, 0, NULL, size, out);
}

static AudioDeviceID default_device(void)
{
    AudioDeviceID device = kAudioObjectUnknown;
    UInt32 size = sizeof(device);
    if (property(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice,
                 kAudioObjectPropertyScopeGlobal, &size, &device))
        return kAudioObjectUnknown;
    return device;
}

/* Reads the complete output property into a buffer of the size the device reports.
   The caller frees the buffer. Returns NULL on failure or for an empty property. */
static void *whole_property(AudioDeviceID device, AudioObjectPropertySelector selector, UInt32 *size)
{
    AudioObjectPropertyAddress address = {selector, kAudioObjectPropertyScopeOutput, 0};
    if (calls.size(device, &address, 0, NULL, size) || !*size)
        return NULL;
    void *out = calloc(1, *size);
    if (out && calls.get(device, &address, 0, NULL, size, out)) {
        free(out);
        out = NULL;
    }
    return out;
}

unsigned sound_coreaudio_speakers(void)
{
    AudioDeviceID device;
    if (!load() || !(device = default_device()))
        return 0;
    UInt32 size = 0, channels = 0;
    AudioBufferList *streams = whole_property(device, kAudioDevicePropertyStreamConfiguration, &size);
    if (!streams)
        return 0;
    for (UInt32 i = 0; i < streams->mNumberBuffers; ++i)
        channels += streams->mBuffers[i].mNumberChannels;
    free(streams);
    if (channels < sound_output_most_channels)
        return 2;
    /* six wires are not yet six speakers: the layout has to name a centre and a low frequency */
    AudioChannelLayout *layout = whole_property(device, kAudioDevicePropertyPreferredChannelLayout, &size);
    if (!layout)
        return 2;
    int centre = 0, low = 0;
    AudioChannelLayoutTag tag = layout->mChannelLayoutTag;
    if (tag == kAudioChannelLayoutTag_UseChannelDescriptions) {
        for (UInt32 i = 0; i < layout->mNumberChannelDescriptions; ++i) {
            centre |= layout->mChannelDescriptions[i].mChannelLabel == kAudioChannelLabel_Center;
            low |= layout->mChannelDescriptions[i].mChannelLabel == kAudioChannelLabel_LFEScreen;
        }
    } else {
        centre = low = tag == kAudioChannelLayoutTag_MPEG_5_1_A || tag == kAudioChannelLayoutTag_MPEG_5_1_B ||
                       tag == kAudioChannelLayoutTag_MPEG_5_1_C || tag == kAudioChannelLayoutTag_MPEG_5_1_D ||
                       tag == kAudioChannelLayoutTag_MPEG_7_1_A || tag == kAudioChannelLayoutTag_MPEG_7_1_C;
    }
    free(layout);
    return centre && low ? sound_output_most_channels : 2;
}

/* What the device itself holds back, in the output's frames. */
static unsigned device_latency(AudioDeviceID device)
{
    UInt32 latency = 0, safety = 0, buffer = 0, size = sizeof(UInt32);
    Float64 rate = 0;
    property(device, kAudioDevicePropertyLatency, kAudioObjectPropertyScopeOutput, &size, &latency);
    size = sizeof(UInt32);
    property(device, kAudioDevicePropertySafetyOffset, kAudioObjectPropertyScopeOutput, &size, &safety);
    size = sizeof(UInt32);
    property(device, kAudioDevicePropertyBufferFrameSize, kAudioObjectPropertyScopeOutput, &size, &buffer);
    size = sizeof(rate);
    if (property(device, kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, &size, &rate) ||
        rate < 8000)
        return 0;
    double frames = ((double)latency + safety + buffer) * sound_output_rate / rate;
    return frames < sound_output_rate ? (unsigned)frames : 0;
}

static AudioQueueRef queue;
static AudioQueueBufferRef blocks[block_count];
static unsigned frames_in[block_count]; /* 0: ours; else handed over, not played */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t returned = PTHREAD_COND_INITIALIZER;
static unsigned next; /* the block that is filled next */
static unsigned width; /* channels */
static unsigned latency; /* the device's own, in frames */
static int running; /* playing, not paused */

/* Marks the returned buffer available and wakes the waiting writer.
   The Audio Queue calls this on its own thread. */
static void done(void *unused, AudioQueueRef from, AudioQueueBufferRef buffer)
{
    (void)unused;
    (void)from;
    pthread_mutex_lock(&lock);
    frames_in[(uintptr_t)buffer->mUserData] = 0;
    pthread_cond_signal(&returned);
    pthread_mutex_unlock(&lock);
}

/* The frames handed over and not played, and how many blocks they are. */
static unsigned in_flight(unsigned *many)
{
    unsigned frames = 0, n = 0;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < block_count; ++i) {
        frames += frames_in[i];
        n += frames_in[i] != 0;
    }
    pthread_mutex_unlock(&lock);
    if (many)
        *many = n;
    return frames;
}

/* Waits for block INDEX and returns 1 if it is available when the waits end.
   Each wait uses up 10 ms of the limit even if another block wakes the writer early. */
static int take_back(unsigned index)
{
    pthread_mutex_lock(&lock);
    for (unsigned waited = 0; frames_in[index] && waited < patience_ms; waited += wait_interval_ms) {
        const struct timespec pause = {0, wait_interval_ms * 1000000L}; /* relative: the wall clock can be set */
        pthread_cond_timedwait_relative_np(&returned, &lock, &pause);
    }
    int ours = !frames_in[index];
    pthread_mutex_unlock(&lock);
    return ours;
}

/* Ends the queue at once, with what it has not played. */
static void let_go(void)
{
    if (!queue)
        return;
    /* without the lock: both wait for callbacks, which take it */
    calls.stop(queue, true);
    calls.dispose(queue, true); /* frees the blocks too */
    queue = NULL;
    pthread_mutex_lock(&lock);
    memset(frames_in, 0, sizeof(frames_in));
    pthread_mutex_unlock(&lock);
}

static int lost(void)
{
    let_go();
    return 0;
}

int sound_coreaudio_open(void)
{
    AudioDeviceID device;
    if (!load())
        return -1;
    let_go();
    if (!(device = default_device()))
        return 0;
    width = sound_output_channels();
    const AudioStreamBasicDescription form = {
        .mSampleRate = sound_output_rate, .mFormatID = kAudioFormatLinearPCM,
        .mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked,
        .mBytesPerPacket = 2 * width, .mFramesPerPacket = 1, .mBytesPerFrame = 2 * width,
        .mChannelsPerFrame = width, .mBitsPerChannel = 16,
    };
    /* no run loop: the queue calls back on a thread of its own */
    if (calls.make(&form, done, NULL, NULL, NULL, 0, &queue)) {
        queue = NULL;
        return 0;
    }
    if (width == sound_output_most_channels) {
        /* L R C LFE Ls Rs, which is output.h's order */
        AudioChannelLayout layout = {.mChannelLayoutTag = kAudioChannelLayoutTag_MPEG_5_1_A};
        if (calls.set(queue, kAudioQueueProperty_ChannelLayout, &layout, sizeof(layout)))
            return lost();
    }
    for (unsigned i = 0; i < block_count; ++i) {
        if (calls.allocate(queue, sound_host_period * 2 * width, &blocks[i]))
            return lost();
        blocks[i]->mUserData = (void *)(uintptr_t)i;
    }
    latency = device_latency(device);
    next = 0;
    running = 0;
    return 1;
}

/* Submits one buffer and returns 1 when the queue accepts it and any required start succeeds.
   Wait for a full reserve before starting playback or restarting after an underrun.
   On failure, release the queue and return 0 so the writer can try to reopen the device.
   host_output.h gives the contracts for play, holding and finish. */
static int play(const int16_t *samples, unsigned frames)
{
    if (!queue || !take_back(next))
        return lost();
    unsigned many;
    in_flight(&many);
    /* Every block handed over has played: the device ran dry. It is paused
       until it has its first few blocks again or the output closes. */
    if (running && !many) {
        sound_host_underrun();
        if (calls.pause(queue))
            return lost();
        running = 0;
    }
    AudioQueueBufferRef block = blocks[next];
    block->mAudioDataByteSize = frames * 2 * width;
    memcpy(block->mAudioData, samples, block->mAudioDataByteSize);
    pthread_mutex_lock(&lock);
    frames_in[next] = frames;
    pthread_mutex_unlock(&lock);
    if (calls.enqueue(queue, block, 0, NULL))
        return lost();
    next = (next + 1) % block_count;
    in_flight(&many);
    if (!running && many >= sound_host_first_writes()) {
        if (calls.start(queue, NULL))
            return lost();
        running = 1;
    }
    return 1;
}

static unsigned holding(void)
{
    return in_flight(NULL) + latency;
}

static void finish(int played)
{
    if (!queue)
        return;
    unsigned many;
    in_flight(&many);
    if (played && many) {
        if (!running && calls.start(queue, NULL))
            played = 0;
        if (played)
            calls.flush(queue);
        for (unsigned i = 0; played && i < block_count; ++i)
            played = take_back((next + i) % block_count);
    }
    let_go();
}

const struct sound_host sound_coreaudio_host = {"coreaudio", play, finish, 0, sound_host_reserve, holding};
