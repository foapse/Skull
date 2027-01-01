#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#define SHADOW_SIZE 2048
#define FLOATS_PER_VERTEX 9
#define UNIFORM_FLOATS 48
#define SAMPLES 4
#define RELEASE(kind, x) do { if (x) { wgpu##kind##Release(x); (x) = NULL; } } while (0)

typedef struct {
    WGPUTexture texture;
    WGPUTextureView view;
} Target;

static struct {
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPURenderPipeline solid, shadow, sky;
    WGPUBuffer uniforms, vertices, readback;
    uint64_t vertex_capacity;
    WGPUBindGroup frame_group, shadow_group;
    Target shadow_map, color, depth, resolved;
    uint32_t width, height, row_bytes;
    int ready, failed;
} g;

static WGPUStringView text(const char *s) {
    WGPUStringView view = {s, s ? strlen(s) : 0};
    return view;
}

static void on_error(WGPUDevice const *device, WGPUErrorType type, WGPUStringView message,
                     void *userdata1, void *userdata2) {
    (void)device; (void)type; (void)userdata1; (void)userdata2;
    fprintf(stderr, "skull.wgpu: %.*s\n", (int)message.length, message.data);
    g.failed = 1;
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

static void on_map(WGPUMapAsyncStatus status, WGPUStringView message, void *userdata1, void *userdata2) {
    (void)message; (void)userdata2;
    *(int *)userdata1 = status == WGPUMapAsyncStatus_Success ? 1 : -1;
}

static int request_adapter(WGPUInstanceBackend backends, int fallback) {
    WGPUInstanceExtras extras = {0};
    extras.chain.sType = (WGPUSType)WGPUSType_InstanceExtras;
    extras.backends = backends;
    WGPUInstanceDescriptor instance = {0};
    instance.nextInChain = &extras.chain;
    g.instance = wgpuCreateInstance(&instance);
    if (!g.instance) return 0;

    WGPURequestAdapterOptions options = {0};
    options.powerPreference = WGPUPowerPreference_HighPerformance;
    options.forceFallbackAdapter = fallback;
    WGPURequestAdapterCallbackInfo found = {0};
    found.mode = WGPUCallbackMode_AllowProcessEvents;
    found.callback = on_adapter;
    found.userdata1 = &g.adapter;
    wgpuInstanceRequestAdapter(g.instance, &options, found);
    wgpuInstanceProcessEvents(g.instance);
    if (g.adapter) return 1;
    RELEASE(Instance, g.instance);
    return 0;
}

static int request_device(void) {
    /* Probing every backend costs about 250 ms at startup, so try Vulkan alone first. */
    if (!request_adapter(WGPUInstanceBackend_Vulkan, 0) && !request_adapter(WGPUInstanceBackend_All, 0) &&
        !request_adapter(WGPUInstanceBackend_All, 1)) return 0;

    WGPUDeviceDescriptor descriptor = {0};
    descriptor.uncapturedErrorCallbackInfo.callback = on_error;
    WGPURequestDeviceCallbackInfo opened = {0};
    opened.mode = WGPUCallbackMode_AllowProcessEvents;
    opened.callback = on_device;
    opened.userdata1 = &g.device;
    wgpuAdapterRequestDevice(g.adapter, &descriptor, opened);
    wgpuInstanceProcessEvents(g.instance);
    if (!g.device) return 0;
    g.queue = wgpuDeviceGetQueue(g.device);
    return 1;
}

static WGPUBuffer new_buffer(uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor descriptor = {0};
    descriptor.size = size;
    descriptor.usage = usage;
    return wgpuDeviceCreateBuffer(g.device, &descriptor);
}

static int new_target(Target *target, uint32_t w, uint32_t h, WGPUTextureFormat format,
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
    target->texture = wgpuDeviceCreateTexture(g.device, &descriptor);
    if (!target->texture) return 0;
    target->view = wgpuTextureCreateView(target->texture, NULL);
    return target->view != NULL;
}

static void drop_target(Target *target) {
    RELEASE(TextureView, target->view);
    RELEASE(Texture, target->texture);
}

static WGPURenderPipeline new_pipeline(WGPUShaderModule module, WGPUPipelineLayout layout,
                                       const char *vertex, const char *fragment, int has_vertices,
                                       uint32_t samples, WGPUCullMode cull, int depth_test,
                                       float slope_bias) {
    WGPUVertexAttribute attributes[3] = {0};
    for (int i = 0; i < 3; i++) {
        attributes[i].format = WGPUVertexFormat_Float32x3;
        attributes[i].offset = (uint64_t)i * 3 * sizeof(float);
        attributes[i].shaderLocation = (uint32_t)i;
    }
    WGPUVertexBufferLayout buffer = {0};
    buffer.stepMode = WGPUVertexStepMode_Vertex;
    buffer.arrayStride = FLOATS_PER_VERTEX * sizeof(float);
    buffer.attributeCount = 3;
    buffer.attributes = attributes;

    WGPUColorTargetState target = {0};
    target.format = WGPUTextureFormat_RGBA8Unorm;
    target.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState pixels = {0};
    pixels.module = module;
    pixels.entryPoint = text(fragment);
    pixels.targetCount = 1;
    pixels.targets = &target;

    WGPUDepthStencilState depth = {0};
    depth.format = WGPUTextureFormat_Depth32Float;
    depth.depthWriteEnabled = depth_test ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depth.depthCompare = depth_test ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    depth.stencilFront.compare = WGPUCompareFunction_Always;
    depth.stencilBack.compare = WGPUCompareFunction_Always;
    depth.depthBiasSlopeScale = slope_bias;

    WGPURenderPipelineDescriptor descriptor = {0};
    descriptor.layout = layout;
    descriptor.vertex.module = module;
    descriptor.vertex.entryPoint = text(vertex);
    descriptor.vertex.bufferCount = has_vertices ? 1 : 0;
    descriptor.vertex.buffers = has_vertices ? &buffer : NULL;
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = cull;
    descriptor.depthStencil = &depth;
    descriptor.multisample.count = samples;
    descriptor.multisample.mask = 0xFFFFFFFFu;
    descriptor.fragment = fragment ? &pixels : NULL;
    return wgpuDeviceCreateRenderPipeline(g.device, &descriptor);
}

static int create_pipelines(const uint8_t *shader, size_t shader_len) {
    WGPUShaderSourceWGSL source = {0};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code.data = (const char *)shader;
    source.code.length = shader_len;
    WGPUShaderModuleDescriptor module_descriptor = {0};
    module_descriptor.nextInChain = &source.chain;
    WGPUShaderModule module = wgpuDeviceCreateShaderModule(g.device, &module_descriptor);
    if (!module || g.failed) return 0;

    WGPUBindGroupLayoutEntry frame_entry = {0};
    frame_entry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    frame_entry.buffer.type = WGPUBufferBindingType_Uniform;
    WGPUBindGroupLayoutEntry shadow_entries[2] = {0};
    shadow_entries[0].visibility = WGPUShaderStage_Fragment;
    shadow_entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
    shadow_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    shadow_entries[1].binding = 1;
    shadow_entries[1].visibility = WGPUShaderStage_Fragment;
    shadow_entries[1].sampler.type = WGPUSamplerBindingType_Comparison;

    WGPUBindGroupLayoutDescriptor layout_descriptor = {0};
    layout_descriptor.entryCount = 1;
    layout_descriptor.entries = &frame_entry;
    WGPUBindGroupLayout layouts[2];
    layouts[0] = wgpuDeviceCreateBindGroupLayout(g.device, &layout_descriptor);
    layout_descriptor.entryCount = 2;
    layout_descriptor.entries = shadow_entries;
    layouts[1] = wgpuDeviceCreateBindGroupLayout(g.device, &layout_descriptor);

    WGPUPipelineLayoutDescriptor pipeline_descriptor = {0};
    pipeline_descriptor.bindGroupLayouts = layouts;
    pipeline_descriptor.bindGroupLayoutCount = 1;
    WGPUPipelineLayout frame_only = wgpuDeviceCreatePipelineLayout(g.device, &pipeline_descriptor);
    pipeline_descriptor.bindGroupLayoutCount = 2;
    WGPUPipelineLayout lit = wgpuDeviceCreatePipelineLayout(g.device, &pipeline_descriptor);

    g.solid = new_pipeline(module, lit, "vs_main", "fs_main", 1, SAMPLES, WGPUCullMode_Back, 1, 0);
    g.shadow = new_pipeline(module, frame_only, "vs_shadow", NULL, 1, 1, WGPUCullMode_None, 1, 2.0f);
    g.sky = new_pipeline(module, frame_only, "vs_sky", "fs_sky", 0, SAMPLES, WGPUCullMode_Back, 0, 0);

    g.uniforms = new_buffer(UNIFORM_FLOATS * sizeof(float), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!new_target(&g.shadow_map, SHADOW_SIZE, SHADOW_SIZE, WGPUTextureFormat_Depth32Float, 1,
                    WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding)) return 0;

    WGPUSamplerDescriptor sampler_descriptor = {0};
    sampler_descriptor.addressModeU = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.addressModeV = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.addressModeW = WGPUAddressMode_ClampToEdge;
    sampler_descriptor.magFilter = WGPUFilterMode_Linear;
    sampler_descriptor.minFilter = WGPUFilterMode_Linear;
    sampler_descriptor.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    sampler_descriptor.lodMaxClamp = 32.0f;
    sampler_descriptor.compare = WGPUCompareFunction_LessEqual;
    sampler_descriptor.maxAnisotropy = 1;
    WGPUSampler sampler = wgpuDeviceCreateSampler(g.device, &sampler_descriptor);

    WGPUBindGroupEntry uniform_entry = {0};
    uniform_entry.buffer = g.uniforms;
    uniform_entry.size = UNIFORM_FLOATS * sizeof(float);
    WGPUBindGroupDescriptor group_descriptor = {0};
    group_descriptor.layout = layouts[0];
    group_descriptor.entryCount = 1;
    group_descriptor.entries = &uniform_entry;
    g.frame_group = wgpuDeviceCreateBindGroup(g.device, &group_descriptor);

    WGPUBindGroupEntry shadow_bindings[2] = {0};
    shadow_bindings[0].textureView = g.shadow_map.view;
    shadow_bindings[1].binding = 1;
    shadow_bindings[1].sampler = sampler;
    group_descriptor.layout = layouts[1];
    group_descriptor.entryCount = 2;
    group_descriptor.entries = shadow_bindings;
    g.shadow_group = wgpuDeviceCreateBindGroup(g.device, &group_descriptor);

    wgpuSamplerRelease(sampler);
    wgpuPipelineLayoutRelease(frame_only);
    wgpuPipelineLayoutRelease(lit);
    wgpuBindGroupLayoutRelease(layouts[0]);
    wgpuBindGroupLayoutRelease(layouts[1]);
    wgpuShaderModuleRelease(module);
    return g.solid && g.shadow && g.sky && g.frame_group && g.shadow_group && !g.failed;
}

static int resize(uint32_t w, uint32_t h) {
    if (g.width == w && g.height == h) return 1;
    drop_target(&g.color);
    drop_target(&g.depth);
    drop_target(&g.resolved);
    RELEASE(Buffer, g.readback);
    g.width = g.height = 0;

    if (!new_target(&g.color, w, h, WGPUTextureFormat_RGBA8Unorm, SAMPLES,
                    WGPUTextureUsage_RenderAttachment)) return 0;
    if (!new_target(&g.depth, w, h, WGPUTextureFormat_Depth32Float, SAMPLES,
                    WGPUTextureUsage_RenderAttachment)) return 0;
    if (!new_target(&g.resolved, w, h, WGPUTextureFormat_RGBA8Unorm, 1,
                    WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc)) return 0;
    g.row_bytes = (w * 4 + 255) & ~255u;
    g.readback = new_buffer((uint64_t)g.row_bytes * h, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    if (!g.readback || g.failed) return 0;
    g.width = w;
    g.height = h;
    return 1;
}

static int upload(const float *data, size_t floats) {
    uint64_t bytes = (uint64_t)floats * sizeof(float);
    if (bytes > g.vertex_capacity) {
        RELEASE(Buffer, g.vertices);
        g.vertex_capacity = (bytes + bytes / 2 + 3) & ~(uint64_t)3;
        g.vertices = new_buffer(g.vertex_capacity, WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
        if (!g.vertices || g.failed) { g.vertex_capacity = 0; return 0; }
    }
    wgpuQueueWriteBuffer(g.queue, g.vertices, 0, data, bytes);
    return 1;
}

static WGPURenderPassDepthStencilAttachment depth_attachment(WGPUTextureView view) {
    WGPURenderPassDepthStencilAttachment depth = {0};
    depth.view = view;
    depth.depthLoadOp = WGPULoadOp_Clear;
    depth.depthStoreOp = WGPUStoreOp_Store;
    depth.depthClearValue = 1.0f;
    return depth;
}

static void encode(WGPUCommandEncoder encoder, const float *uniforms, uint32_t count) {
    int space = uniforms[44] > 0.5f;

    WGPURenderPassDepthStencilAttachment depth = depth_attachment(g.shadow_map.view);
    WGPURenderPassDescriptor shadow_pass = {0};
    shadow_pass.depthStencilAttachment = &depth;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &shadow_pass);
    if (space && count) {
        wgpuRenderPassEncoderSetPipeline(pass, g.shadow);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g.frame_group, 0, NULL);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g.vertices, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, count, 1, 0, 0);
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPURenderPassColorAttachment color = {0};
    color.view = g.color.view;
    color.resolveTarget = g.resolved.view;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Discard;
    color.clearValue.r = uniforms[40];
    color.clearValue.g = uniforms[41];
    color.clearValue.b = uniforms[42];
    color.clearValue.a = 1.0;
    depth = depth_attachment(g.depth.view);
    WGPURenderPassDescriptor main_pass = {0};
    main_pass.colorAttachmentCount = 1;
    main_pass.colorAttachments = &color;
    main_pass.depthStencilAttachment = &depth;
    pass = wgpuCommandEncoderBeginRenderPass(encoder, &main_pass);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, g.frame_group, 0, NULL);
    if (space) {
        wgpuRenderPassEncoderSetPipeline(pass, g.sky);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    }
    if (count) {
        wgpuRenderPassEncoderSetPipeline(pass, g.solid);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, g.shadow_group, 0, NULL);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g.vertices, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, count, 1, 0, 0);
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);

    WGPUTexelCopyTextureInfo from = {0};
    from.texture = g.resolved.texture;
    from.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo to = {0};
    to.buffer = g.readback;
    to.layout.bytesPerRow = g.row_bytes;
    to.layout.rowsPerImage = g.height;
    WGPUExtent3D size = {g.width, g.height, 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &from, &to, &size);
}

static int read_back(uint8_t *out) {
    int state = 0;
    size_t bytes = (size_t)g.row_bytes * g.height;
    WGPUBufferMapCallbackInfo info = {0};
    info.mode = WGPUCallbackMode_AllowProcessEvents;
    info.callback = on_map;
    info.userdata1 = &state;
    wgpuBufferMapAsync(g.readback, WGPUMapMode_Read, 0, bytes, info);
    wgpuDevicePoll(g.device, 1, NULL);
    wgpuInstanceProcessEvents(g.instance);
    if (state != 1) return 0;
    const uint8_t *data = wgpuBufferGetConstMappedRange(g.readback, 0, bytes);
    if (!data) return 0;
    size_t row = (size_t)g.width * 4;
    for (uint32_t y = 0; y < g.height; y++)
        memcpy(out + y * row, data + (size_t)y * g.row_bytes, row);
    wgpuBufferUnmap(g.readback);
    return 1;
}

int32_t skull_wgpu_draw(const uint8_t *shader, size_t shader_len, const float *verts, size_t floats,
                        const float *uniforms, size_t uniform_len, uint32_t w, uint32_t h,
                        uint8_t *out, size_t out_len) {
    if (uniform_len != UNIFORM_FLOATS || !w || !h || w > 8192 || h > 8192 ||
        out_len < (size_t)w * h * 4) return 1;
    if (!g.ready) {
        if (!g.device && !request_device()) return 2;
        if (!create_pipelines(shader, shader_len)) return 3;
        g.ready = 1;
    }
    g.failed = 0;
    if (!resize(w, h)) return 4;
    if (floats && !upload(verts, floats)) return 5;
    wgpuQueueWriteBuffer(g.queue, g.uniforms, 0, uniforms, UNIFORM_FLOATS * sizeof(float));

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(g.device, NULL);
    encode(encoder, uniforms, (uint32_t)(floats / FLOATS_PER_VERTEX));
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, NULL);
    wgpuQueueSubmit(g.queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);

    if (!read_back(out)) return 6;
    return g.failed ? 7 : 0;
}
