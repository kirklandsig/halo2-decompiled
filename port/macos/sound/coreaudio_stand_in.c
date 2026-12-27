/* port/macos/sound/coreaudio_stand_in.c: a stand-in for the AudioToolbox and
   CoreAudio calls that coreaudio.c makes, for build.py. A thread plays the
   queued buffers at the pace of a device, by the clock; nothing is heard. It
   says when it is paused, which coreaudio.c does when the device ran dry.
     CA_STAND_IN_RECORD=FILE  what was played is added to that file
     CA_STAND_IN_DIE_AFTER=N  the first queue returns no buffer after N
     CA_STAND_IN_ABSENT=N     no default device for the first N questions
     CA_STAND_IN_SPEAKERS=6   the default device is a 5.1 one
     CA_STAND_IN_NEED_LAYOUT  a six-channel queue must have its layout set */
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { most = 16, reset_after_ns = 20000000 };
struct OpaqueAudioQueue {
    AudioQueueOutputCallback done;
    void *context;
    AudioStreamBasicDescription form;
    AudioQueueBufferRef queued[most], made[most];
    unsigned first, count, buffers, played, die_after, layout;
    int running, closing;
    pthread_t thread;
    pthread_mutex_t lock;
};

static int number(const char *name)
{
    const char *text = getenv(name);
    return text ? atoi(text) : 0;
}

static void *player(void *argument)
{
    AudioQueueRef q = argument;
    uint64_t due = 0; /* when the buffer being played ends */
    pthread_mutex_lock(&q->lock);
    while (!q->closing) {
        if (!q->running || !q->count || (q->die_after && q->played >= q->die_after)) {
            pthread_mutex_unlock(&q->lock);
            usleep(1000);
            pthread_mutex_lock(&q->lock);
            continue;
        }
        AudioQueueBufferRef b = q->queued[q->first];
        pthread_mutex_unlock(&q->lock);
        uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (due + reset_after_ns < now) /* Start from now for the first buffer or when the deadline is over 20 ms late. */
            due = now;
        due += 1000000000ull * (b->mAudioDataByteSize / q->form.mBytesPerFrame) / (unsigned)q->form.mSampleRate;
        if (due > now)
            usleep((due - now) / 1000);
        const char *path = getenv("CA_STAND_IN_RECORD");
        FILE *record = path ? fopen(path, "ab") : NULL;
        if (record) {
            fwrite(b->mAudioData, 1, b->mAudioDataByteSize, record);
            fclose(record);
        }
        pthread_mutex_lock(&q->lock);
        q->first = (q->first + 1) % most;
        --q->count;
        ++q->played;
        pthread_mutex_unlock(&q->lock);
        q->done(q->context, q, b);
        pthread_mutex_lock(&q->lock);
    }
    pthread_mutex_unlock(&q->lock);
    return NULL;
}

OSStatus AudioQueueNewOutput(const AudioStreamBasicDescription *form, AudioQueueOutputCallback done, void *context,
                             CFRunLoopRef loop, CFStringRef mode, UInt32 flags, AudioQueueRef *out)
{
    static int made;
    AudioQueueRef q = calloc(1, sizeof(*q));
    q->done = done;
    q->context = context;
    q->form = *form;
    q->die_after = made++ ? 0 : number("CA_STAND_IN_DIE_AFTER");
    pthread_mutex_init(&q->lock, NULL);
    pthread_create(&q->thread, NULL, player, q);
    *out = q;
    return 0;
}

OSStatus AudioQueueAllocateBuffer(AudioQueueRef q, UInt32 bytes, AudioQueueBufferRef *out)
{
    AudioQueueBuffer value = {.mAudioDataBytesCapacity = bytes, .mAudioData = malloc(bytes)};
    *out = malloc(sizeof(value));
    memcpy(*out, &value, sizeof(value));
    q->made[q->buffers++] = *out;
    return 0;
}

OSStatus AudioQueueEnqueueBuffer(AudioQueueRef q, AudioQueueBufferRef b, UInt32 n,
                                 const AudioStreamPacketDescription *d)
{
    if (getenv("CA_STAND_IN_NEED_LAYOUT") && q->form.mChannelsPerFrame == 6 && !q->layout)
        return -1;
    pthread_mutex_lock(&q->lock);
    q->queued[(q->first + q->count++) % most] = b;
    pthread_mutex_unlock(&q->lock);
    return 0;
}

OSStatus AudioQueueSetProperty(AudioQueueRef q, AudioQueuePropertyID id, const void *data, UInt32 size)
{
    if (id == kAudioQueueProperty_ChannelLayout)
        q->layout = ((const AudioChannelLayout *)data)->mChannelLayoutTag == kAudioChannelLayoutTag_MPEG_5_1_A;
    return 0;
}

static OSStatus set_running(AudioQueueRef q, int running)
{
    pthread_mutex_lock(&q->lock);
    q->running = running;
    pthread_mutex_unlock(&q->lock);
    return 0;
}

OSStatus AudioQueueStart(AudioQueueRef q, const AudioTimeStamp *when) { return set_running(q, 1); }
OSStatus AudioQueuePause(AudioQueueRef q)
{
    fprintf(stderr, "stand-in: paused after %u buffers\n", q->played);
    return set_running(q, 0);
}
OSStatus AudioQueueFlush(AudioQueueRef q) { return 0; }
OSStatus AudioQueueStop(AudioQueueRef q, Boolean now) { return set_running(q, 0); }

OSStatus AudioQueueDispose(AudioQueueRef q, Boolean now)
{
    pthread_mutex_lock(&q->lock);
    q->closing = 1;
    pthread_mutex_unlock(&q->lock);
    pthread_join(q->thread, NULL);
    for (unsigned i = 0; i < q->buffers; ++i) {
        free(q->made[i]->mAudioData);
        free(q->made[i]);
    }
    free(q);
    return 0;
}

OSStatus AudioObjectGetPropertyDataSize(AudioObjectID object, const AudioObjectPropertyAddress *address,
                                        UInt32 qualifier_size, const void *qualifier, UInt32 *size)
{
    *size = address->mSelector == kAudioDevicePropertyStreamConfiguration ? sizeof(AudioBufferList)
                                                                          : sizeof(AudioChannelLayout);
    return 0;
}

OSStatus AudioObjectGetPropertyData(AudioObjectID object, const AudioObjectPropertyAddress *address,
                                    UInt32 qualifier_size, const void *qualifier, UInt32 *size, void *out)
{
    static int asked;
    int speakers = number("CA_STAND_IN_SPEAKERS") == 6 ? 6 : 2;
    switch (address->mSelector) {
    case kAudioHardwarePropertyDefaultOutputDevice:
        *(AudioDeviceID *)out = asked++ < number("CA_STAND_IN_ABSENT") ? kAudioObjectUnknown : 42;
        return 0;
    case kAudioDevicePropertyStreamConfiguration:
        *(AudioBufferList *)out = (AudioBufferList){1, {{(UInt32)speakers, 0, NULL}}};
        return 0;
    case kAudioDevicePropertyPreferredChannelLayout:
        *(AudioChannelLayout *)out = (AudioChannelLayout){
            .mChannelLayoutTag = speakers == 6 ? kAudioChannelLayoutTag_MPEG_5_1_A : kAudioChannelLayoutTag_Stereo};
        return 0;
    }
    return -1;
}
