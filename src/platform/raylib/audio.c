#include <raylib.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "../../platform.h"

// Single producer, single consumer: raylib plays from its own thread
// The device takes samples in bursts of ~30 ms: PREBUFFER covers the gap between two
#define QUEUE_SIZE 4096
#define PREBUFFER  1536 // 47 ms
static int16_t queue[QUEUE_SIZE][2];
static atomic_uint queue_read, queue_write;

static void play(void* buffer, unsigned int frames) {
    int16_t (*out)[2] = buffer;
    unsigned int read = queue_read, available = queue_write - read;
    static bool playing = false;
    if (available == 0)         playing = false;
    if (available >= PREBUFFER) playing = true;
    unsigned int count = !playing ? 0 : frames < available ? frames : available;
    for (unsigned int i = 0; i < count; i++) memcpy(out[i], queue[(read + i) % QUEUE_SIZE], sizeof(out[i]));
    memset(out + count, 0, (frames - count) * sizeof(out[0]));
    queue_read = read + count;
}

void audio_init(void) {
    InitAudioDevice();
    atexit(CloseAudioDevice);
    if (!IsAudioDeviceReady()) return;
    AudioStream stream = LoadAudioStream(GBE_SAMPLE_RATE, 16, 2);
    SetAudioStreamCallback(stream, play);
    PlayAudioStream(stream);
}

void audio_write(const int16_t (*samples)[2], int count) {
    unsigned int write = queue_write;
    if (QUEUE_SIZE - (write - queue_read) < (unsigned int)count) return; // full: drop them
    for (int i = 0; i < count; i++) memcpy(queue[(write + i) % QUEUE_SIZE], samples[i], sizeof(samples[i]));
    queue_write = write + count;
}
