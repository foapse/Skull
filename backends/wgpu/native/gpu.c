#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#define SHADOW_SIZE 2048
#define VERTEX_FLOATS 8
#define INSTANCE_FLOATS 24
#define MAX_MESHES 4096
#define MAX_TEXTURES 4096
#define BATCH_WORDS 4
#define OVERLAY_FLOATS 6
#define UNIFORM_FLOATS 572
#define SAMPLES 4
#define SCENE_FORMAT WGPUTextureFormat_RGBA16Float
#define PICTURE_FORMAT WGPUTextureFormat_RGBA8Unorm
#define BLOOM_LEVELS 5
#define RELEASE(kind, x) do { if (x) { wgpu##kind##Release(x); (x) = NULL; } } while (0)

typedef struct {
    WGPUTexture texture;
    WGPUTextureView view;
} Target;

typedef struct {
    WGPUBuffer buffer;
    uint64_t capacity;
} Stream;

typedef struct {
    WGPUBuffer buffer;
    uint32_t count;
} Mesh;

typedef struct {
    Target target;
    WGPUBindGroup group;
} Image;

/* The last pass writes to a window or to a readback texture, which may differ in format. */
typedef struct {
    WGPUTextureFormat format;
    WGPURenderPipeline present, overlay;
} Output;

static struct {
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPUShaderModule module;
    WGPUBindGroupLayout layouts[4];
    WGPUPipelineLayout frame_only, casting, lit, textured;
    WGPURenderPipeline solid, shadow, sky, bright, down, up;
    WGPUSampler smooth_sampler, wrap_sampler, block_sampler;
    Image images[MAX_TEXTURES];
    Output outputs[2];
    WGPUBuffer uniforms;
    Mesh meshes[MAX_MESHES];
    Stream instances, overlay;
    WGPUBindGroup frame_group, shadow_group, present_group, down_groups[BLOOM_LEVELS], up_groups[BLOOM_LEVELS];
    Target shadow_map, color, depth, resolved, picture, bloom[BLOOM_LEVELS];
    WGPUBuffer readback;
    uint32_t width, height, row_bytes;
    WGPUSurface surface;
    uint64_t window;
    WGPUTextureFormat surface_format;
    uint32_t surface_width, surface_height;
    int ready, failed;
} g;

typedef struct {
    const uint8_t *shader;
    size_t shader_len;
    const float *instances;
    size_t instance_floats;
    const uint32_t *batches;
    size_t batch_words;
    const float *uniforms;
    size_t uniform_len;
    const float *overlay;
    size_t overlay_floats;
    uint32_t width, height;
} Job;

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

typedef struct {
    const char *vertex, *fragment;
    WGPUPipelineLayout layout;
    WGPUTextureFormat format;
    uint32_t samples, stride, attributes, instanced;
    WGPUVertexFormat formats[3];
    WGPUCullMode cull;
    int depth, depth_test, blend;
    float slope_bias;
} Recipe;

static WGPURenderPipeline new_pipeline(Recipe r) {
    WGPUVertexAttribute attributes[9] = {0};
    uint64_t offset = 0;
    uint32_t location = 0;
    for (; location < r.attributes; location++) {
        attributes[location].format = r.formats[location];
        attributes[location].offset = offset;
        attributes[location].shaderLocation = location;
        offset += r.formats[location] == WGPUVertexFormat_Float32x2 ? 8
                : r.formats[location] == WGPUVertexFormat_Float32x3 ? 12 : 16;
    }
    for (uint32_t i = 0; r.instanced && i < INSTANCE_FLOATS / 4; i++, location++) {
        attributes[location].format = WGPUVertexFormat_Float32x4;
        attributes[location].offset = (uint64_t)i * 16;
        attributes[location].shaderLocation = location;
    }
    WGPUVertexBufferLayout buffers[2] = {0};
    buffers[0].stepMode = WGPUVertexStepMode_Vertex;
    buffers[0].arrayStride = r.stride;
    buffers[0].attributeCount = r.attributes;
    buffers[0].attributes = attributes;
    buffers[1].stepMode = WGPUVertexStepMode_Instance;
    buffers[1].arrayStride = INSTANCE_FLOATS * 4;
    buffers[1].attributeCount = location - r.attributes;
    buffers[1].attributes = attributes + r.attributes;

    WGPUBlendState over = {
        {WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_OneMinusSrcAlpha},
        {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha},
    };
    if (r.blend == 2) {
        WGPUBlendComponent add = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_One};
        over.color = over.alpha = add;
    }
    WGPUColorTargetState target = {0};
    target.format = r.format;
    target.writeMask = WGPUColorWriteMask_All;
    target.blend = r.blend ? &over : NULL;
    WGPUFragmentState pixels = {0};
    pixels.module = g.module;
    pixels.entryPoint = text(r.fragment);
    pixels.targetCount = 1;
    pixels.targets = &target;

    WGPUDepthStencilState depth = {0};
    depth.format = WGPUTextureFormat_Depth32Float;
    depth.depthWriteEnabled = r.depth_test ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depth.depthCompare = r.depth_test ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    depth.stencilFront.compare = WGPUCompareFunction_Always;
    depth.stencilBack.compare = WGPUCompareFunction_Always;
    depth.depthBiasSlopeScale = r.slope_bias;

    WGPURenderPipelineDescriptor descriptor = {0};
    descriptor.layout = r.layout;
    descriptor.vertex.module = g.module;
    descriptor.vertex.entryPoint = text(r.vertex);
    descriptor.vertex.bufferCount = r.instanced ? 2 : r.attributes ? 1 : 0;
    descriptor.vertex.buffers = r.attributes ? buffers : NULL;
    descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    descriptor.primitive.frontFace = WGPUFrontFace_CCW;
    descriptor.primitive.cullMode = r.cull;
    descriptor.depthStencil = r.depth ? &depth : NULL;
    descriptor.multisample.count = r.samples;
    descriptor.multisample.mask = 0xFFFFFFFFu;
    if (r.format == WGPUTextureFormat_Undefined) pixels.targetCount = 0;
    descriptor.fragment = r.fragment ? &pixels : NULL;
    return wgpuDeviceCreateRenderPipeline(g.device, &descriptor);
}

static WGPUBindGroup new_group(WGPUBindGroupLayout layout, const WGPUBindGroupEntry *entries, size_t count) {
    WGPUBindGroupDescriptor descriptor = {0};
    descriptor.layout = layout;
    descriptor.entryCount = count;
    descriptor.entries = entries;
    return wgpuDeviceCreateBindGroup(g.device, &descriptor);
}

static WGPUBindGroupLayout new_layout(const WGPUBindGroupLayoutEntry *entries, size_t count) {
    WGPUBindGroupLayoutDescriptor descriptor = {0};
    descriptor.entryCount = count;
    descriptor.entries = entries;
    return wgpuDeviceCreateBindGroupLayout(g.device, &descriptor);
}

static WGPUPipelineLayout new_pipeline_layout(WGPUBindGroupLayout first, WGPUBindGroupLayout second,
                                              WGPUBindGroupLayout third) {
    WGPUBindGroupLayout all[3] = {first, second, third};
    WGPUPipelineLayoutDescriptor descriptor = {0};
    descriptor.bindGroupLayouts = all;
    descriptor.bindGroupLayoutCount = third ? 3 : second ? 2 : 1;
    return wgpuDeviceCreatePipelineLayout(g.device, &descriptor);
}

/* Colors are weighted by alpha, so transparent texels do not darken the edges of smaller levels. */
static void halve(const uint8_t *from, uint32_t w, uint32_t h, uint8_t *to, uint32_t half_w, uint32_t half_h) {
    for (uint32_t y = 0; y < half_h; y++) {
        for (uint32_t x = 0; x < half_w; x++) {
            uint32_t sum[3] = {0}, plain[3] = {0}, alpha = 0;
            for (uint32_t k = 0; k < 4; k++) {
                uint32_t sx = x * 2 + (k & 1), sy = y * 2 + (k >> 1);
                const uint8_t *p = from + 4 * ((size_t)(sy < h ? sy : h - 1) * w + (sx < w ? sx : w - 1));
                for (int c = 0; c < 3; c++) {
                    sum[c] += p[c] * p[3];
                    plain[c] += p[c];
                }
                alpha += p[3];
            }
            uint8_t *out = to + 4 * ((size_t)y * half_w + x);
            for (int c = 0; c < 3; c++)
                out[c] = (uint8_t)(alpha ? (sum[c] + alpha / 2) / alpha : plain[c] / 4);
            out[3] = (uint8_t)((alpha + 2) / 4);
        }
    }
}

static void write_level(WGPUTexture texture, uint32_t level, const uint8_t *data, uint32_t w, uint32_t h) {
    WGPUTexelCopyTextureInfo to = {0};
    to.texture = texture;
    to.mipLevel = level;
    to.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferLayout layout = {0};
    layout.bytesPerRow = w * 4;
    layout.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuQueueWriteTexture(g.queue, &to, data, (size_t)w * h * 4, &layout, &size);
}

static int store_image(uint32_t id, uint32_t w, uint32_t h, const uint8_t *pixels) {
    Image *image = &g.images[id];
    RELEASE(BindGroup, image->group);
    drop_target(&image->target);

    uint32_t levels = 1;
    while ((w >> levels) || (h >> levels)) levels++;
    WGPUTextureDescriptor descriptor = {0};
    descriptor.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size.width = w;
    descriptor.size.height = h;
    descriptor.size.depthOrArrayLayers = 1;
    descriptor.format = PICTURE_FORMAT;
    descriptor.mipLevelCount = levels;
    descriptor.sampleCount = 1;
    image->target.texture = wgpuDeviceCreateTexture(g.device, &descriptor);
    if (!image->target.texture) return 0;
    image->target.view = wgpuTextureCreateView(image->target.texture, NULL);
    if (!image->target.view) return 0;

    write_level(image->target.texture, 0, pixels, w, h);
    uint8_t *owned = NULL;
    for (uint32_t level = 1; level < levels; level++) {
        uint32_t half_w = w > 1 ? w / 2 : 1, half_h = h > 1 ? h / 2 : 1;
        uint8_t *smaller = malloc((size_t)half_w * half_h * 4);
        if (!smaller) { free(owned); return 0; }
        halve(owned ? owned : pixels, w, h, smaller, half_w, half_h);
        write_level(image->target.texture, level, smaller, half_w, half_h);
        free(owned);
        owned = smaller;
        w = half_w;
        h = half_h;
    }
    free(owned);

    WGPUBindGroupEntry entries[3] = {0};
    entries[0].textureView = image->target.view;
    entries[1].binding = 1;
    entries[1].sampler = g.wrap_sampler;
    entries[2].binding = 2;
    entries[2].sampler = g.block_sampler;
    image->group = new_group(g.layouts[3], entries, 3);
    return image->group != NULL;
}

static int setup(const uint8_t *shader, size_t shader_len) {
    WGPUShaderSourceWGSL source = {0};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code.data = (const char *)shader;
    source.code.length = shader_len;
    WGPUShaderModuleDescriptor module_descriptor = {0};
    module_descriptor.nextInChain = &source.chain;
    g.module = wgpuDeviceCreateShaderModule(g.device, &module_descriptor);
    if (!g.module || g.failed) return 0;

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
    WGPUBindGroupLayoutEntry post_entries[3] = {0};
    for (int i = 0; i < 3; i++) {
        post_entries[i].binding = (uint32_t)i;
        post_entries[i].visibility = WGPUShaderStage_Fragment;
    }
    post_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    post_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    post_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    post_entries[2].texture.sampleType = WGPUTextureSampleType_Float;
    post_entries[2].texture.viewDimension = WGPUTextureViewDimension_2D;

    g.layouts[0] = new_layout(&frame_entry, 1);
    g.layouts[1] = new_layout(shadow_entries, 2);
    g.layouts[2] = new_layout(post_entries, 3);
    WGPUBindGroupLayoutEntry image_entries[3] = {0};
    for (int i = 0; i < 3; i++) {
        image_entries[i].binding = (uint32_t)i;
        image_entries[i].visibility = WGPUShaderStage_Fragment;
    }
    image_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    image_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    image_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    image_entries[2].sampler.type = WGPUSamplerBindingType_Filtering;
    g.layouts[3] = new_layout(image_entries, 3);

    g.frame_only = new_pipeline_layout(g.layouts[0], NULL, NULL);
    g.casting = new_pipeline_layout(g.layouts[0], g.layouts[3], NULL);
    g.lit = new_pipeline_layout(g.layouts[0], g.layouts[3], g.layouts[1]);
    g.textured = new_pipeline_layout(g.layouts[0], g.layouts[2], NULL);

    Recipe mesh = {"vs_main", "fs_main", g.lit, SCENE_FORMAT, SAMPLES, VERTEX_FLOATS * 4, 3, 1,
                   {WGPUVertexFormat_Float32x3, WGPUVertexFormat_Float32x3, WGPUVertexFormat_Float32x2},
                   WGPUCullMode_Back, 1, 1, 0, 0};
    g.solid = new_pipeline(mesh);
    Recipe caster = mesh;
    caster.vertex = "vs_shadow";
    caster.fragment = "fs_shadow";
    caster.layout = g.casting;
    caster.format = WGPUTextureFormat_Undefined;
    caster.samples = 1;
    caster.cull = WGPUCullMode_None;
    caster.slope_bias = 2.0f;
    g.shadow = new_pipeline(caster);
    Recipe sky = {"vs_full", "fs_sky", g.frame_only, SCENE_FORMAT, SAMPLES, 0, 0, 0, {0},
                  WGPUCullMode_Back, 1, 0, 0, 0};
    g.sky = new_pipeline(sky);
    Recipe post = {"vs_full", "fs_bright", g.textured, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    g.bright = new_pipeline(post);
    post.fragment = "fs_down";
    g.down = new_pipeline(post);
    post.fragment = "fs_up";
    post.blend = 2;
    g.up = new_pipeline(post);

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
    WGPUSamplerDescriptor smooth = sampler_descriptor;
    smooth.compare = WGPUCompareFunction_Undefined;
    g.smooth_sampler = wgpuDeviceCreateSampler(g.device, &smooth);
    WGPUSamplerDescriptor wrap = smooth;
    wrap.addressModeU = wrap.addressModeV = WGPUAddressMode_Repeat;
    wrap.mipmapFilter = WGPUMipmapFilterMode_Linear;
    wrap.maxAnisotropy = 8;
    g.wrap_sampler = wgpuDeviceCreateSampler(g.device, &wrap);
    WGPUSamplerDescriptor block = wrap;
    block.magFilter = block.minFilter = WGPUFilterMode_Nearest;
    block.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    block.maxAnisotropy = 1;
    g.block_sampler = wgpuDeviceCreateSampler(g.device, &block);
    const uint8_t white[4] = {255, 255, 255, 255};
    if (!store_image(0, 1, 1, white)) return 0;

    WGPUBindGroupEntry uniform_entry = {0};
    uniform_entry.buffer = g.uniforms;
    uniform_entry.size = UNIFORM_FLOATS * sizeof(float);
    g.frame_group = new_group(g.layouts[0], &uniform_entry, 1);

    WGPUBindGroupEntry shadow_bindings[2] = {0};
    shadow_bindings[0].textureView = g.shadow_map.view;
    shadow_bindings[1].binding = 1;
    shadow_bindings[1].sampler = sampler;
    g.shadow_group = new_group(g.layouts[1], shadow_bindings, 2);
    wgpuSamplerRelease(sampler);

    return g.solid && g.shadow && g.sky && g.bright && g.down && g.up && g.frame_group && g.shadow_group && !g.failed;
}

static Output *output_for(WGPUTextureFormat format) {
    for (int i = 0; i < 2; i++) {
        Output *out = &g.outputs[i];
        if (out->present && out->format == format) return out;
        if (out->present) continue;
        Recipe present = {"vs_full", "fs_present", g.textured, format, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
        Recipe overlay = {"vs_overlay", "fs_overlay", g.frame_only, format, 1, OVERLAY_FLOATS * 4, 2, 0,
                          {WGPUVertexFormat_Float32x2, WGPUVertexFormat_Float32x4},
                          WGPUCullMode_None, 0, 0, 1, 0};
        out->format = format;
        out->present = new_pipeline(present);
        out->overlay = new_pipeline(overlay);
        return out->present && out->overlay ? out : NULL;
    }
    return NULL;
}

static WGPUBindGroup post_group(WGPUTextureView first, WGPUTextureView second) {
    WGPUBindGroupEntry entries[3] = {0};
    entries[0].textureView = first;
    entries[1].binding = 1;
    entries[1].sampler = g.smooth_sampler;
    entries[2].binding = 2;
    entries[2].textureView = second;
    return new_group(g.layouts[2], entries, 3);
}

static int resize(uint32_t w, uint32_t h) {
    if (g.width == w && g.height == h) return 1;
    drop_target(&g.color);
    drop_target(&g.depth);
    drop_target(&g.resolved);
    drop_target(&g.picture);
    RELEASE(BindGroup, g.present_group);
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        drop_target(&g.bloom[i]);
        RELEASE(BindGroup, g.down_groups[i]);
        RELEASE(BindGroup, g.up_groups[i]);
    }
    RELEASE(Buffer, g.readback);
    g.width = g.height = 0;

    WGPUTextureUsage sampled = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    if (!new_target(&g.color, w, h, SCENE_FORMAT, SAMPLES, WGPUTextureUsage_RenderAttachment)) return 0;
    if (!new_target(&g.depth, w, h, WGPUTextureFormat_Depth32Float, SAMPLES,
                    WGPUTextureUsage_RenderAttachment)) return 0;
    if (!new_target(&g.resolved, w, h, SCENE_FORMAT, 1, sampled)) return 0;
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        uint32_t bw = w >> (i + 1), bh = h >> (i + 1);
        if (!new_target(&g.bloom[i], bw ? bw : 1, bh ? bh : 1, SCENE_FORMAT, 1, sampled)) return 0;
    }
    /* A pass may not read the texture it writes, so the unused second slot takes the scene. */
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        g.down_groups[i] = post_group(i ? g.bloom[i - 1].view : g.resolved.view, g.resolved.view);
        if (i + 1 < BLOOM_LEVELS) g.up_groups[i] = post_group(g.bloom[i + 1].view, g.resolved.view);
    }
    g.present_group = post_group(g.resolved.view, g.bloom[0].view);
    if (!g.present_group || g.failed) return 0;
    g.width = w;
    g.height = h;
    return 1;
}

static int upload(Stream *stream, const float *data, size_t floats) {
    uint64_t bytes = (uint64_t)floats * sizeof(float);
    if (!bytes) return 1;
    if (bytes > stream->capacity) {
        RELEASE(Buffer, stream->buffer);
        stream->capacity = (bytes + bytes / 2 + 3) & ~(uint64_t)3;
        stream->buffer = new_buffer(stream->capacity, WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
        if (!stream->buffer || g.failed) { stream->capacity = 0; return 0; }
    }
    wgpuQueueWriteBuffer(g.queue, stream->buffer, 0, data, bytes);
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

static WGPURenderPassColorAttachment color_attachment(WGPUTextureView view) {
    WGPURenderPassColorAttachment color = {0};
    color.view = view;
    color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue.a = 1.0;
    return color;
}

static void finish_pass(WGPURenderPassEncoder pass) {
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

static void draw_batches(WGPURenderPassEncoder pass, const Job *job) {
    wgpuRenderPassEncoderSetVertexBuffer(pass, 1, g.instances.buffer, 0, WGPU_WHOLE_SIZE);
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS) {
        const Mesh *mesh = &g.meshes[job->batches[i]];
        uint32_t id = job->batches[i + 1];
        WGPUBindGroup image = id < MAX_TEXTURES && g.images[id].group ? g.images[id].group : g.images[0].group;
        wgpuRenderPassEncoderSetBindGroup(pass, 1, image, 0, NULL);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, mesh->buffer, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, mesh->count, job->batches[i + 3], 0, job->batches[i + 2]);
    }
}

static void encode_scene(WGPUCommandEncoder encoder, const Job *job) {
    const float *u = job->uniforms;
    int space = u[44] > 0.5f;

    WGPURenderPassDepthStencilAttachment depth = depth_attachment(g.shadow_map.view);
    WGPURenderPassDescriptor shadow_pass = {0};
    shadow_pass.depthStencilAttachment = &depth;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &shadow_pass);
    if (space && job->batch_words) {
        wgpuRenderPassEncoderSetPipeline(pass, g.shadow);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, g.frame_group, 0, NULL);
        draw_batches(pass, job);
    }
    finish_pass(pass);

    WGPURenderPassColorAttachment color = color_attachment(g.color.view);
    color.resolveTarget = g.resolved.view;
    color.storeOp = WGPUStoreOp_Discard;
    color.clearValue.r = u[40];
    color.clearValue.g = u[41];
    color.clearValue.b = u[42];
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
    if (job->batch_words) {
        wgpuRenderPassEncoderSetPipeline(pass, g.solid);
        wgpuRenderPassEncoderSetBindGroup(pass, 2, g.shadow_group, 0, NULL);
        draw_batches(pass, job);
    }
    finish_pass(pass);
}

static void post_pass(WGPUCommandEncoder encoder, WGPURenderPipeline pipeline, WGPUBindGroup group,
                      WGPUTextureView target, WGPULoadOp load) {
    WGPURenderPassColorAttachment color = color_attachment(target);
    color.loadOp = load;
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, g.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, group, 0, NULL);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    finish_pass(pass);
}

/* Shrinks the bright parts level by level, then adds them back up into the largest one. */
static void encode_bloom(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[44] <= 0.5f) return;
    for (int i = 0; i < BLOOM_LEVELS; i++)
        post_pass(encoder, i ? g.down : g.bright, g.down_groups[i], g.bloom[i].view, WGPULoadOp_Clear);
    for (int i = BLOOM_LEVELS - 2; i >= 0; i--)
        post_pass(encoder, g.up, g.up_groups[i], g.bloom[i].view, WGPULoadOp_Load);
}

static void encode_output(WGPUCommandEncoder encoder, const Job *job, const Output *out, WGPUTextureView view) {
    WGPURenderPassColorAttachment color = color_attachment(view);
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, g.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetPipeline(pass, out->present);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, g.present_group, 0, NULL);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    uint32_t count = (uint32_t)(job->overlay_floats / OVERLAY_FLOATS);
    if (count) {
        wgpuRenderPassEncoderSetPipeline(pass, out->overlay);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, g.overlay.buffer, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, count, 1, 0, 0);
    }
    finish_pass(pass);
}

static int ensure_ready(const uint8_t *shader, size_t shader_len) {
    if (g.ready) return 0;
    if (!g.device && !request_device()) return 2;
    if (!setup(shader, shader_len)) return 3;
    g.ready = 1;
    return 0;
}

static int prepare(const Job *job) {
    if (job->uniform_len != UNIFORM_FLOATS || !job->width || !job->height ||
        job->width > 8192 || job->height > 8192) return 1;
    int code = ensure_ready(job->shader, job->shader_len);
    if (code) return code;
    size_t count = job->instance_floats / INSTANCE_FLOATS;
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS) {
        if (job->batches[i] >= MAX_MESHES || !g.meshes[job->batches[i]].buffer) return 9;
        if ((uint64_t)job->batches[i + 2] + job->batches[i + 3] > count) return 1;
    }
    g.failed = 0;
    if (!resize(job->width, job->height)) return 4;
    if (!upload(&g.instances, job->instances, job->instance_floats)) return 5;
    if (!upload(&g.overlay, job->overlay, job->overlay_floats)) return 5;
    wgpuQueueWriteBuffer(g.queue, g.uniforms, 0, job->uniforms, UNIFORM_FLOATS * sizeof(float));
    return 0;
}

int32_t skull_wgpu_mesh(const uint8_t *shader, size_t shader_len, uint32_t id, const float *verts, size_t floats) {
    if (id >= MAX_MESHES || !floats || floats % VERTEX_FLOATS) return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    Mesh *mesh = &g.meshes[id];
    RELEASE(Buffer, mesh->buffer);
    mesh->buffer = new_buffer((uint64_t)floats * sizeof(float), WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
    if (!mesh->buffer) return 5;
    wgpuQueueWriteBuffer(g.queue, mesh->buffer, 0, verts, floats * sizeof(float));
    mesh->count = (uint32_t)(floats / VERTEX_FLOATS);
    return 0;
}

int32_t skull_wgpu_texture(const uint8_t *shader, size_t shader_len, uint32_t id, uint32_t w, uint32_t h,
                           const uint8_t *pixels, size_t pixels_len) {
    if (!id || id >= MAX_TEXTURES || !w || !h || w > 8192 || h > 8192 || pixels_len < (size_t)w * h * 4)
        return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    g.failed = 0;
    if (!store_image(id, w, h, pixels)) return 5;
    return g.failed ? 7 : 0;
}

static void submit(WGPUCommandEncoder encoder) {
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, NULL);
    wgpuQueueSubmit(g.queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);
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

int32_t skull_wgpu_draw(const uint8_t *shader, size_t shader_len, const float *instances, size_t instance_floats,
                        const uint32_t *batches, size_t batch_words, const float *uniforms, size_t uniform_len,
                        const float *overlay, size_t overlay_floats, uint32_t w, uint32_t h,
                        uint8_t *pixels, size_t pixels_len) {
    Job job = {shader, shader_len, instances, instance_floats, batches, batch_words,
               uniforms, uniform_len, overlay, overlay_floats, w, h};
    if (pixels_len < (size_t)w * h * 4) return 1;
    int code = prepare(&job);
    if (code) return code;
    Output *out = output_for(PICTURE_FORMAT);
    if (!out) return 3;
    if (!g.picture.view) {
        if (!new_target(&g.picture, w, h, PICTURE_FORMAT, 1,
                        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc)) return 4;
        g.row_bytes = (w * 4 + 255) & ~255u;
        g.readback = new_buffer((uint64_t)g.row_bytes * h, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
        if (!g.readback) return 4;
    }

    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(g.device, NULL);
    encode_scene(encoder, &job);
    encode_bloom(encoder, &job);
    encode_output(encoder, &job, out, g.picture.view);
    WGPUTexelCopyTextureInfo from = {0};
    from.texture = g.picture.texture;
    from.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo to = {0};
    to.buffer = g.readback;
    to.layout.bytesPerRow = g.row_bytes;
    to.layout.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &from, &to, &size);
    submit(encoder);

    if (!read_back(pixels)) return 6;
    return g.failed ? 7 : 0;
}

static int attach_window(uint64_t window) {
    if (g.surface && g.window == window) return 1;
    RELEASE(Surface, g.surface);
    WGPUSurfaceSourceWindowsHWND source = {0};
    source.chain.sType = WGPUSType_SurfaceSourceWindowsHWND;
    source.hinstance = GetModuleHandleW(NULL);
    source.hwnd = (void *)(uintptr_t)window;
    WGPUSurfaceDescriptor descriptor = {0};
    descriptor.nextInChain = &source.chain;
    g.surface = wgpuInstanceCreateSurface(g.instance, &descriptor);
    if (!g.surface) return 0;
    g.window = window;
    g.surface_width = g.surface_height = 0;

    WGPUSurfaceCapabilities can = {0};
    if (wgpuSurfaceGetCapabilities(g.surface, g.adapter, &can) != WGPUStatus_Success || !can.formatCount)
        return 0;
    /* The shaders already write display values, so an sRGB surface would brighten them twice. */
    g.surface_format = can.formats[0];
    for (size_t i = 0; i < can.formatCount; i++) {
        if (can.formats[i] == WGPUTextureFormat_BGRA8Unorm || can.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
            g.surface_format = can.formats[i];
            break;
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(can);
    return 1;
}

static void configure(uint32_t w, uint32_t h) {
    WGPUSurfaceConfiguration config = {0};
    config.device = g.device;
    config.format = g.surface_format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = w;
    config.height = h;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    config.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(g.surface, &config);
    g.surface_width = w;
    g.surface_height = h;
}

int32_t skull_wgpu_present(uint64_t window, const uint8_t *shader, size_t shader_len, const float *instances,
                           size_t instance_floats, const uint32_t *batches, size_t batch_words,
                           const float *uniforms, size_t uniform_len, const float *overlay,
                           size_t overlay_floats, uint32_t w, uint32_t h) {
    Job job = {shader, shader_len, instances, instance_floats, batches, batch_words,
               uniforms, uniform_len, overlay, overlay_floats, w, h};
    int code = prepare(&job);
    if (code) return code;
    if (!attach_window(window)) return 8;
    Output *out = output_for(g.surface_format);
    if (!out) return 3;
    if (g.surface_width != w || g.surface_height != h) configure(w, h);

    WGPUSurfaceTexture next = {0};
    wgpuSurfaceGetCurrentTexture(g.surface, &next);
    if (next.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        next.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        /* Resizing or minimizing can invalidate the surface for a frame. */
        if (next.texture) wgpuTextureRelease(next.texture);
        configure(w, h);
        return 0;
    }
    WGPUTextureView view = wgpuTextureCreateView(next.texture, NULL);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(g.device, NULL);
    encode_scene(encoder, &job);
    encode_bloom(encoder, &job);
    encode_output(encoder, &job, out, view);
    submit(encoder);
    wgpuSurfacePresent(g.surface);
    wgpuTextureViewRelease(view);
    wgpuTextureRelease(next.texture);
    return g.failed ? 7 : 0;
}
