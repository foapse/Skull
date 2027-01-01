#define COBJMACROS
#include "mixer.h"
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <mmreg.h>

static const GUID enumerator_class = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const GUID enumerator_id = {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
static const GUID client_id = {0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
static const GUID render_id = {0xF294ACFC, 0x3146, 0x4483, {0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2}};

typedef struct {
    IMMDevice *device;
    IAudioClient *client;
    IAudioRenderClient *render;
    UINT32 frames;
} Output;

static struct {
    HANDLE thread, wake, ready;
    int32_t result;
} player;

static void close_output(Output *out) {
    if (out->client) IAudioClient_Stop(out->client);
    if (out->render) IAudioRenderClient_Release(out->render);
    if (out->client) IAudioClient_Release(out->client);
    if (out->device) IMMDevice_Release(out->device);
    *out = (Output){0};
}

/* Shared mode with a 20 ms buffer. Windows converts to whatever the device wants. */
static int open_output(Output *out) {
    IMMDeviceEnumerator *devices = NULL;
    if (FAILED(CoCreateInstance(&enumerator_class, NULL, CLSCTX_ALL, &enumerator_id, (void **)&devices))) return 0;
    HRESULT found = IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices, eRender, eConsole, &out->device);
    IMMDeviceEnumerator_Release(devices);
    if (FAILED(found)) return 0;
    if (FAILED(IMMDevice_Activate(out->device, &client_id, CLSCTX_ALL, NULL, (void **)&out->client))) return 0;

    WAVEFORMATEX format = {0};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = OUTPUT_RATE;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = OUTPUT_RATE * 8;
    DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                  AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (FAILED(IAudioClient_Initialize(out->client, AUDCLNT_SHAREMODE_SHARED, flags, 200000, 0, &format, NULL)))
        return 0;
    if (FAILED(IAudioClient_SetEventHandle(out->client, player.wake))) return 0;
    if (FAILED(IAudioClient_GetBufferSize(out->client, &out->frames))) return 0;
    if (FAILED(IAudioClient_GetService(out->client, &render_id, (void **)&out->render))) return 0;
    return SUCCEEDED(IAudioClient_Start(out->client));
}

static int feed(Output *out) {
    UINT32 queued = 0;
    if (FAILED(IAudioClient_GetCurrentPadding(out->client, &queued))) return 0;
    UINT32 room = out->frames - queued;
    if (!room) return 1;
    BYTE *data = NULL;
    if (FAILED(IAudioRenderClient_GetBuffer(out->render, room, &data))) return 0;
    mixer_mix((float *)data, room);
    return SUCCEEDED(IAudioRenderClient_ReleaseBuffer(out->render, room, 0));
}

static DWORD WINAPI run(LPVOID unused) {
    (void)unused;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    Output out = {0};
    int open = open_output(&out);
    player.result = open ? 0 : 1;
    SetEvent(player.ready);
    if (!open) {
        close_output(&out);
        CoUninitialize();
        return 0;
    }
    for (;;) {
        WaitForSingleObject(player.wake, 200);
        /* Unplugging the device ends the stream, so keep trying to open the new default one. */
        if (open && !feed(&out)) {
            close_output(&out);
            open = 0;
        }
        if (!open) {
            Sleep(500);
            open = open_output(&out);
            if (!open) close_output(&out);
        }
    }
}

/* The thread lives as long as the program. */
int32_t skull_audio_start(void) {
    mixer_init();
    if (player.thread) return player.result;
    player.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    player.ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    player.thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    if (!player.thread) return 2;
    SetThreadPriority(player.thread, THREAD_PRIORITY_TIME_CRITICAL);
    WaitForSingleObject(player.ready, 3000);
    return player.result;
}
