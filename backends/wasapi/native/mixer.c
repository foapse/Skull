#include "mixer.h"
#include <stdlib.h>
#include <string.h>

#define MAX_SOUNDS 1024
#define MAX_VOICES 64

typedef struct {
    float *data;
    size_t frames;
    uint32_t channels, rate;
} Clip;

typedef struct {
    uint32_t handle, id;
    double at;
    float left, right, pitch;
    int looping;
} Voice;

static struct {
    CRITICAL_SECTION lock;
    Clip clips[MAX_SOUNDS];
    Voice voices[MAX_VOICES];
    uint32_t next;
    float volume;
} mix;

static INIT_ONCE once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK prepare(PINIT_ONCE flag, PVOID parameter, PVOID *context) {
    (void)flag; (void)parameter; (void)context;
    InitializeCriticalSection(&mix.lock);
    mix.volume = 1.0f;
    return TRUE;
}

void mixer_init(void) {
    InitOnceExecuteOnce(&once, prepare, NULL, NULL);
}

static void add(Voice *voice, float *out, size_t frames) {
    const Clip *clip = &mix.clips[voice->id];
    double step = (double)voice->pitch * clip->rate / OUTPUT_RATE;
    for (size_t f = 0; f < frames; f++) {
        if (voice->at >= (double)clip->frames) {
            if (!voice->looping) { voice->handle = 0; return; }
            while (voice->at >= (double)clip->frames) voice->at -= (double)clip->frames;
        }
        size_t i = (size_t)voice->at;
        size_t j = i + 1 < clip->frames ? i + 1 : voice->looping ? 0 : i;
        float t = (float)(voice->at - (double)i);
        const float *a = clip->data + i * clip->channels, *b = clip->data + j * clip->channels;
        uint32_t second = clip->channels - 1;
        out[f * 2] += (a[0] + (b[0] - a[0]) * t) * voice->left * mix.volume;
        out[f * 2 + 1] += (a[second] + (b[second] - a[second]) * t) * voice->right * mix.volume;
        voice->at += step;
    }
    if (!voice->looping && voice->at >= (double)clip->frames) voice->handle = 0;
}

void mixer_mix(float *out, size_t frames) {
    mixer_init();
    memset(out, 0, frames * 2 * sizeof(float));
    EnterCriticalSection(&mix.lock);
    for (int i = 0; i < MAX_VOICES; i++)
        if (mix.voices[i].handle) add(&mix.voices[i], out, frames);
    LeaveCriticalSection(&mix.lock);
    for (size_t i = 0; i < frames * 2; i++) out[i] = out[i] > 1.0f ? 1.0f : out[i] < -1.0f ? -1.0f : out[i];
}

void skull_audio_render(float *out, size_t count) {
    mixer_mix(out, count / 2);
}

int32_t skull_audio_load(uint32_t id, const float *samples, size_t count, uint32_t channels, uint32_t rate) {
    if (id >= MAX_SOUNDS || !count || (channels != 1 && channels != 2) || count < channels || !rate) return 1;
    float *copy = malloc(count * sizeof(float));
    if (!copy) return 2;
    memcpy(copy, samples, count * sizeof(float));
    mixer_init();
    EnterCriticalSection(&mix.lock);
    for (int i = 0; i < MAX_VOICES; i++)
        if (mix.voices[i].handle && mix.voices[i].id == id) mix.voices[i].handle = 0;
    free(mix.clips[id].data);
    mix.clips[id] = (Clip){copy, count / channels, channels, rate};
    LeaveCriticalSection(&mix.lock);
    return 0;
}

uint32_t skull_audio_play(uint32_t id, float left, float right, float pitch, uint32_t looping) {
    mixer_init();
    uint32_t handle = 0;
    EnterCriticalSection(&mix.lock);
    if (id < MAX_SOUNDS && mix.clips[id].data && pitch > 0.0f) {
        /* When every voice is busy, the oldest one that would end anyway makes room. */
        Voice *free_voice = NULL, *oldest = NULL;
        for (int i = 0; i < MAX_VOICES && !free_voice; i++) {
            Voice *v = &mix.voices[i];
            if (!v->handle) free_voice = v;
            else if (!v->looping && (!oldest || v->handle < oldest->handle)) oldest = v;
        }
        Voice *use = free_voice ? free_voice : oldest;
        if (use) {
            handle = ++mix.next;
            *use = (Voice){handle, id, 0.0, left, right, pitch, looping != 0};
        }
    }
    LeaveCriticalSection(&mix.lock);
    return handle;
}

void skull_audio_adjust(uint32_t handle, float left, float right) {
    mixer_init();
    EnterCriticalSection(&mix.lock);
    for (int i = 0; handle && i < MAX_VOICES; i++)
        if (mix.voices[i].handle == handle) {
            mix.voices[i].left = left;
            mix.voices[i].right = right;
        }
    LeaveCriticalSection(&mix.lock);
}

void skull_audio_bend(uint32_t handle, float pitch) {
    mixer_init();
    EnterCriticalSection(&mix.lock);
    for (int i = 0; handle && pitch > 0.0f && i < MAX_VOICES; i++)
        if (mix.voices[i].handle == handle) mix.voices[i].pitch = pitch;
    LeaveCriticalSection(&mix.lock);
}

void skull_audio_stop(uint32_t handle) {
    mixer_init();
    EnterCriticalSection(&mix.lock);
    for (int i = 0; i < MAX_VOICES; i++)
        if (!handle || mix.voices[i].handle == handle) mix.voices[i].handle = 0;
    LeaveCriticalSection(&mix.lock);
}

void skull_audio_volume(float level) {
    mixer_init();
    EnterCriticalSection(&mix.lock);
    mix.volume = level < 0.0f ? 0.0f : level;
    LeaveCriticalSection(&mix.lock);
}
