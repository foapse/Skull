#include "gpu.h"

Gpu gpu;

WGPUStringView gpu_text(const char *s) {
    WGPUStringView view = {s, s ? strlen(s) : 0};
    return view;
}

static void on_error(WGPUDevice const *device, WGPUErrorType type, WGPUStringView message,
                     void *userdata1, void *userdata2) {
    (void)device; (void)type; (void)userdata1; (void)userdata2;
    fprintf(stderr, "skull.wgpu: %.*s\n", (int)message.length, message.data);
    gpu.failed = 1;
}

static void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message,
                       void *userdata1, void *userdata2) {
    (void)message; (void)userdata2;
    if (status == WGPURequestAdapterStatus_Success) *(WGPUAdapter *)userdata1 = adapter;
}

static void on_device(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message,
                      void *userdata1, void *userdata2) {
    (void)message; (void)userdata2;
    if (status == WGPURequestDeviceStatus_Success) *(WGPUDevice *)userdata1 = device;
}

void gpu_on_map(WGPUMapAsyncStatus status, WGPUStringView message, void *userdata1, void *userdata2) {
    (void)message; (void)userdata2;
    *(int *)userdata1 = status == WGPUMapAsyncStatus_Success ? 1 : -1;
}

static int request_adapter(WGPUInstanceBackend backends, int fallback) {
    WGPUInstanceExtras extras = {0};
    extras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    extras.backends = backends;
    WGPUInstanceDescriptor instance = {0};
    instance.nextInChain = &extras.chain;
    gpu.instance = wgpuCreateInstance(&instance);
    if (!gpu.instance) return 0;

    WGPURequestAdapterOptions options = {0};
    options.powerPreference = WGPUPowerPreference_HighPerformance;
    options.forceFallbackAdapter = fallback;
    WGPURequestAdapterCallbackInfo found = {0};
    found.mode = WGPUCallbackMode_AllowProcessEvents;
    found.callback = on_adapter;
    found.userdata1 = &gpu.adapter;
    wgpuInstanceRequestAdapter(gpu.instance, &options, found);
    wgpuInstanceProcessEvents(gpu.instance);
    if (gpu.adapter) return 1;
    RELEASE(Instance, gpu.instance);
    return 0;
}

int gpu_request_device(void) {
    /* Probing every backend costs about 250 ms at startup, so try Vulkan alone first. */
    if (!request_adapter(WGPUInstanceBackend_Vulkan, 0) && !request_adapter(WGPUInstanceBackend_All, 0) &&
        !request_adapter(WGPUInstanceBackend_All, 1)) return 0;

    WGPUDeviceDescriptor descriptor = {0};
    descriptor.uncapturedErrorCallbackInfo.callback = on_error;
    WGPURequestDeviceCallbackInfo opened = {0};
    opened.mode = WGPUCallbackMode_AllowProcessEvents;
    opened.callback = on_device;
    opened.userdata1 = &gpu.device;
    wgpuAdapterRequestDevice(gpu.adapter, &descriptor, opened);
    wgpuInstanceProcessEvents(gpu.instance);
    if (!gpu.device) return 0;
    gpu.queue = wgpuDeviceGetQueue(gpu.device);
    return 1;
}

WGPUBuffer gpu_new_buffer(uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor descriptor = {0};
    descriptor.size = size;
    descriptor.usage = usage;
    return wgpuDeviceCreateBuffer(gpu.device, &descriptor);
}

int gpu_new_target(Target *target, uint32_t w, uint32_t h, WGPUTextureFormat format,
                      uint32_t samples, WGPUTextureUsage usage) {
    WGPUTextureDescriptor descriptor = {0};
    descriptor.usage = usage;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size.width = w;
    descriptor.size.height = h;
    descriptor.size.depthOrArrayLayers = 1;
    descriptor.format = format;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = samples;
    target->texture = wgpuDeviceCreateTexture(gpu.device, &descriptor);
    if (!target->texture) return 0;
    target->view = wgpuTextureCreateView(target->texture, NULL);
    return target->view != NULL;
}

void gpu_drop_target(Target *target) {
    RELEASE(TextureView, target->view);
    RELEASE(Texture, target->texture);
}
