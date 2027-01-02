#include "gpu.h"

typedef struct {
    const char *vertex, *fragment;
    WGPUPipelineLayout layout;
    WGPUTextureFormat format;
    uint32_t samples, stride, attributes, instanced;
    WGPUVertexFormat formats[6];
    WGPUCullMode cull;
    int depth, depth_test, blend;
    float slope_bias;
    /* The attributes advance per instance rather than per vertex. */
    int per_instance;
} Recipe;

static WGPURenderPipeline new_pipeline(Recipe r) {
    WGPUVertexAttribute attributes[16] = {0};
    uint64_t offset = 0;
    uint32_t location = 0;
    for (; location < r.attributes; location++) {
        attributes[location].format = r.formats[location];
        attributes[location].offset = offset;
        /* Color, joints and weights sit after the instance data in the shader's numbering. */
        attributes[location].shaderLocation = location < 3 ? location : 10 + (location - 3);
        offset += r.formats[location] == WGPUVertexFormat_Float32x2 ? 8
                : r.formats[location] == WGPUVertexFormat_Float32x3 ? 12 : 16;
    }
    for (uint32_t i = 0; r.instanced && i < INSTANCE_FLOATS / 4; i++, location++) {
        attributes[location].format = WGPUVertexFormat_Float32x4;
        attributes[location].offset = (uint64_t)i * 16;
        attributes[location].shaderLocation = 3 + i;
    }
    WGPUVertexBufferLayout buffers[2] = {0};
    buffers[0].stepMode = r.per_instance ? WGPUVertexStepMode_Instance : WGPUVertexStepMode_Vertex;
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
    } else if (r.blend == 4) {
        /* Light added on top of what is there, which is dimmed by the alpha; its own alpha stays. */
        WGPUBlendComponent over_it = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_SrcAlpha};
        WGPUBlendComponent kept = {WGPUBlendOperation_Add, WGPUBlendFactor_Zero, WGPUBlendFactor_One};
        over.color = over_it;
        over.alpha = kept;
    } else if (r.blend == 3) {
        /* Colors that already carry their coverage: none of it adds light, all of it covers. */
        WGPUBlendComponent carried = {WGPUBlendOperation_Add, WGPUBlendFactor_One, WGPUBlendFactor_OneMinusSrcAlpha};
        over.color = over.alpha = carried;
    }
    WGPUColorTargetState target = {0};
    target.format = r.format;
    target.writeMask = WGPUColorWriteMask_All;
    target.blend = r.blend ? &over : NULL;
    WGPUFragmentState pixels = {0};
    pixels.module = gpu.module;
    pixels.entryPoint = gpu_text(r.fragment);
    pixels.targetCount = 1;
    pixels.targets = &target;

    WGPUDepthStencilState depth = {0};
    depth.format = WGPUTextureFormat_Depth32Float;
    depth.depthWriteEnabled = r.depth_test == 1 ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    depth.depthCompare = r.depth_test ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    depth.stencilFront.compare = WGPUCompareFunction_Always;
    depth.stencilBack.compare = WGPUCompareFunction_Always;
    depth.depthBiasSlopeScale = r.slope_bias;

    WGPURenderPipelineDescriptor descriptor = {0};
    descriptor.layout = r.layout;
    descriptor.vertex.module = gpu.module;
    descriptor.vertex.entryPoint = gpu_text(r.vertex);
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
    return wgpuDeviceCreateRenderPipeline(gpu.device, &descriptor);
}

WGPUBindGroup gpu_new_group(WGPUBindGroupLayout layout, const WGPUBindGroupEntry *entries, size_t count) {
    WGPUBindGroupDescriptor descriptor = {0};
    descriptor.layout = layout;
    descriptor.entryCount = count;
    descriptor.entries = entries;
    return wgpuDeviceCreateBindGroup(gpu.device, &descriptor);
}

static WGPUBindGroupLayout new_layout(const WGPUBindGroupLayoutEntry *entries, size_t count) {
    WGPUBindGroupLayoutDescriptor descriptor = {0};
    descriptor.entryCount = count;
    descriptor.entries = entries;
    return wgpuDeviceCreateBindGroupLayout(gpu.device, &descriptor);
}

static WGPUPipelineLayout new_pipeline_layout(WGPUBindGroupLayout first, WGPUBindGroupLayout second,
                                              WGPUBindGroupLayout third) {
    WGPUBindGroupLayout all[3] = {first, second, third};
    WGPUPipelineLayoutDescriptor descriptor = {0};
    descriptor.bindGroupLayouts = all;
    descriptor.bindGroupLayoutCount = third ? 3 : second ? 2 : 1;
    return wgpuDeviceCreatePipelineLayout(gpu.device, &descriptor);
}

static int group_frame(void) {
    WGPUBindGroupEntry entries[6] = {0};
    entries[0].buffer = gpu.uniforms;
    entries[0].size = UNIFORM_FLOATS * sizeof(float);
    entries[1].binding = 1;
    entries[1].buffer = gpu.joints;
    entries[1].size = gpu.joint_capacity * sizeof(float);
    entries[2].binding = 2;
    entries[2].textureView = gpu.panorama.view;
    entries[3].binding = 3;
    entries[3].sampler = gpu.panorama_sampler;
    entries[4].binding = 4;
    entries[4].buffer = gpu.morphs;
    entries[4].size = gpu.morph_bytes;
    entries[5].binding = 5;
    entries[5].buffer = gpu.probes;
    entries[5].size = wgpuBufferGetSize(gpu.probes);
    gpu.frame_group = gpu_new_group(gpu.layouts[0], entries, 6);
    return gpu.frame_group != NULL;
}

int gpu_fit_joints(size_t floats) {
    if (floats <= gpu.joint_capacity) return 1;
    size_t capacity = floats + floats / 2;
    uint64_t bytes = (uint64_t)capacity * sizeof(float);
    RELEASE(BindGroup, gpu.frame_group);
    RELEASE(Buffer, gpu.joints);
    gpu.joint_capacity = 0;
    gpu.joints = gpu_new_buffer(bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    if (!gpu.joints || gpu.failed) return 0;
    gpu.joint_capacity = capacity;
    return group_frame();
}

int gpu_set_morphs(const float *data, size_t floats) {
    /* A binding cannot be empty, so there is always one entry. */
    uint64_t bytes = floats ? (uint64_t)floats * sizeof(float) : 16;
    RELEASE(BindGroup, gpu.frame_group);
    RELEASE(Buffer, gpu.morphs);
    gpu.morphs = gpu_new_buffer(bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    gpu.morph_bytes = bytes;
    if (!gpu.morphs || gpu.failed) return 0;
    if (floats) wgpuQueueWriteBuffer(gpu.queue, gpu.morphs, 0, data, floats * sizeof(float));
    return group_frame();
}

int gpu_set_panorama(uint32_t w, uint32_t h, const uint8_t *pixels) {
    RELEASE(BindGroup, gpu.frame_group);
    return gpu_upload(&gpu.panorama, w, h, pixels) && group_frame();
}

/* The shadow maps of the lamps: one texture seen as cubes for reading, and face by face for
   drawing. It grows with the level, and past a few lamps each face is smaller. */
int gpu_fit_lamps(uint32_t lamps) {
    if (lamps <= gpu.lamp_room) return 1;
    uint32_t room = lamps <= 6 ? 6 : lamps <= 16 ? 16 : 32;
    uint32_t size = room <= 6 ? 512 : 384;
    RELEASE(BindGroup, gpu.shadow_group);
    for (uint32_t i = 0; i < LAMP_FACES; i++) RELEASE(TextureView, gpu.lamp_faces[i]);
    gpu_drop_target(&gpu.lamp_maps);
    gpu.lamp_room = 0;

    WGPUTextureDescriptor descriptor = {0};
    descriptor.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    descriptor.dimension = WGPUTextureDimension_2D;
    descriptor.size.width = size;
    descriptor.size.height = size;
    descriptor.size.depthOrArrayLayers = room * 6;
    descriptor.format = WGPUTextureFormat_Depth32Float;
    descriptor.mipLevelCount = 1;
    descriptor.sampleCount = 1;
    gpu.lamp_maps.texture = wgpuDeviceCreateTexture(gpu.device, &descriptor);
    if (!gpu.lamp_maps.texture) return 0;
    WGPUTextureViewDescriptor view = {0};
    view.format = WGPUTextureFormat_Depth32Float;
    view.dimension = WGPUTextureViewDimension_CubeArray;
    view.mipLevelCount = 1;
    view.arrayLayerCount = room * 6;
    view.aspect = WGPUTextureAspect_All;
    gpu.lamp_maps.view = wgpuTextureCreateView(gpu.lamp_maps.texture, &view);
    if (!gpu.lamp_maps.view) return 0;
    view.dimension = WGPUTextureViewDimension_2D;
    view.arrayLayerCount = 1;
    for (uint32_t i = 0; i < room * 6; i++) {
        view.baseArrayLayer = i;
        gpu.lamp_faces[i] = wgpuTextureCreateView(gpu.lamp_maps.texture, &view);
        if (!gpu.lamp_faces[i]) return 0;
    }

    WGPUBindGroupEntry entries[4] = {0};
    entries[0].textureView = gpu.shadow_map.view;
    entries[1].binding = 1;
    entries[1].sampler = gpu.shadow_sampler;
    entries[2].binding = 2;
    entries[2].textureView = gpu.lamp_maps.view;
    entries[3].binding = 3;
    entries[3].textureView = gpu.far_map.view;
    gpu.shadow_group = gpu_new_group(gpu.layouts[1], entries, 4);
    if (!gpu.shadow_group) return 0;
    gpu.lamp_room = room;
    return 1;
}

/* Where the matrices of the views from lamps and from the sun are put. */
static int new_views(void) {
    gpu.face_buffer = gpu_new_buffer(VIEW_SLOTS * FACE_STRIDE, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!gpu.face_buffer) return 0;
    WGPUBindGroupEntry entry = {0};
    entry.buffer = gpu.face_buffer;
    entry.size = 16 * sizeof(float);
    gpu.face_group = gpu_new_group(gpu.layouts[5], &entry, 1);
    return gpu.face_group != NULL;
}

static int bounce_pipelines(Recipe mesh);
static int temporal_pipelines(void);
static int exposure_pipeline(void);
static int mist_pipelines(void);
static int focus_pipelines(void);
static int motion_pipelines(Recipe mesh);

int gpu_setup(const uint8_t *shader, size_t shader_len) {
    WGPUShaderSourceWGSL source = {0};
    source.chain.sType = WGPUSType_ShaderSourceWGSL;
    source.code.data = (const char *)shader;
    source.code.length = shader_len;
    WGPUShaderModuleDescriptor module_descriptor = {0};
    module_descriptor.nextInChain = &source.chain;
    gpu.module = wgpuDeviceCreateShaderModule(gpu.device, &module_descriptor);
    if (!gpu.module || gpu.failed) return 0;

    WGPUBindGroupLayoutEntry frame_entries[6] = {0};
    frame_entries[0].visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment | WGPUShaderStage_Compute;
    frame_entries[0].buffer.type = WGPUBufferBindingType_Uniform;
    frame_entries[1].binding = 1;
    frame_entries[1].visibility = WGPUShaderStage_Vertex;
    frame_entries[1].buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
    frame_entries[2].binding = 2;
    frame_entries[2].visibility = WGPUShaderStage_Fragment | WGPUShaderStage_Compute;
    frame_entries[2].texture.sampleType = WGPUTextureSampleType_Float;
    frame_entries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
    frame_entries[3].binding = 3;
    frame_entries[3].visibility = WGPUShaderStage_Fragment | WGPUShaderStage_Compute;
    frame_entries[3].sampler.type = WGPUSamplerBindingType_Filtering;
    frame_entries[4] = frame_entries[1];
    frame_entries[4].binding = 4;
    frame_entries[5] = frame_entries[1];
    frame_entries[5].binding = 5;
    frame_entries[5].visibility = WGPUShaderStage_Fragment | WGPUShaderStage_Compute;
    WGPUBindGroupLayoutEntry shadow_entries[4] = {0};
    shadow_entries[0].visibility = WGPUShaderStage_Fragment;
    shadow_entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
    shadow_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    shadow_entries[1].binding = 1;
    shadow_entries[1].visibility = WGPUShaderStage_Fragment;
    shadow_entries[1].sampler.type = WGPUSamplerBindingType_Comparison;
    shadow_entries[2].binding = 2;
    shadow_entries[2].visibility = WGPUShaderStage_Fragment;
    shadow_entries[2].texture.sampleType = WGPUTextureSampleType_Depth;
    shadow_entries[2].texture.viewDimension = WGPUTextureViewDimension_CubeArray;
    shadow_entries[3] = shadow_entries[0];
    shadow_entries[3].binding = 3;
    WGPUBindGroupLayoutEntry face_entry = {0};
    face_entry.visibility = WGPUShaderStage_Vertex;
    face_entry.buffer.type = WGPUBufferBindingType_Uniform;
    face_entry.buffer.hasDynamicOffset = 1;
    WGPUBindGroupLayoutEntry post_entries[4] = {0};
    for (int i = 0; i < 4; i++) {
        post_entries[i].binding = (uint32_t)i;
        post_entries[i].visibility = WGPUShaderStage_Fragment;
    }
    post_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    post_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    post_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    post_entries[2].texture.sampleType = WGPUTextureSampleType_Float;
    post_entries[2].texture.viewDimension = WGPUTextureViewDimension_2D;
    post_entries[3].texture.sampleType = WGPUTextureSampleType_Float;
    post_entries[3].texture.viewDimension = WGPUTextureViewDimension_2D;
    WGPUBindGroupLayoutEntry depth_entry = {0};
    depth_entry.visibility = WGPUShaderStage_Fragment;
    depth_entry.texture.sampleType = WGPUTextureSampleType_Depth;
    depth_entry.texture.viewDimension = WGPUTextureViewDimension_2D;
    depth_entry.texture.multisampled = 1;

    gpu.layouts[0] = new_layout(frame_entries, 6);
    gpu.layouts[1] = new_layout(shadow_entries, 4);
    gpu.layouts[5] = new_layout(&face_entry, 1);
    gpu.layouts[2] = new_layout(post_entries, 4);
    gpu.layouts[4] = new_layout(&depth_entry, 1);
    WGPUBindGroupLayoutEntry image_entries[6] = {0};
    for (int i = 0; i < 6; i++) {
        image_entries[i].binding = (uint32_t)i;
        image_entries[i].visibility = WGPUShaderStage_Fragment;
    }
    image_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    image_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    image_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    image_entries[2].sampler.type = WGPUSamplerBindingType_Filtering;
    image_entries[3].texture = image_entries[4].texture = image_entries[5].texture = image_entries[0].texture;
    gpu.layouts[3] = new_layout(image_entries, 6);

    WGPUBindGroupLayoutEntry behind_entries[3] = {0};
    for (int i = 0; i < 3; i++) {
        behind_entries[i].binding = (uint32_t)i;
        behind_entries[i].visibility = WGPUShaderStage_Fragment;
    }
    behind_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    behind_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    behind_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    behind_entries[2] = depth_entry;
    behind_entries[2].binding = 2;
    gpu.layouts[6] = new_layout(behind_entries, 3);
    WGPUBindGroupLayout watery[4] = {gpu.layouts[0], gpu.layouts[3], gpu.layouts[1], gpu.layouts[6]};
    WGPUPipelineLayoutDescriptor watery_layout = {0};
    watery_layout.bindGroupLayouts = watery;
    watery_layout.bindGroupLayoutCount = 4;
    gpu.watery = wgpuDeviceCreatePipelineLayout(gpu.device, &watery_layout);

    gpu.frame_only = new_pipeline_layout(gpu.layouts[0], NULL, NULL);
    gpu.casting = new_pipeline_layout(gpu.layouts[0], gpu.layouts[3], NULL);
    gpu.lamp_casting = new_pipeline_layout(gpu.layouts[0], gpu.layouts[3], gpu.layouts[5]);
    gpu.lit = new_pipeline_layout(gpu.layouts[0], gpu.layouts[3], gpu.layouts[1]);
    gpu.textured = new_pipeline_layout(gpu.layouts[0], gpu.layouts[2], NULL);
    gpu.occluding = new_pipeline_layout(gpu.layouts[0], gpu.layouts[4], NULL);

    Recipe mesh = {"vs_main", "fs_main", gpu.lit, SCENE_FORMAT, SAMPLES, VERTEX_FLOATS * 4, 4, 1,
                   {WGPUVertexFormat_Float32x3, WGPUVertexFormat_Float32x3, WGPUVertexFormat_Float32x2, WGPUVertexFormat_Float32x4},
                   WGPUCullMode_Back, 1, 1, 0, 0};
    gpu.solid = new_pipeline(mesh);
    Recipe caster = mesh;
    caster.vertex = "vs_shadow";
    caster.fragment = "fs_shadow";
    caster.layout = gpu.casting;
    caster.format = WGPUTextureFormat_Undefined;
    caster.samples = 1;
    caster.cull = WGPUCullMode_None;
    caster.slope_bias = 2.0f;
    gpu.shadow = new_pipeline(caster);
    Recipe skinned = mesh;
    skinned.vertex = "vs_skinned";
    skinned.stride = RIGGED_FLOATS * 4;
    skinned.attributes = 6;
    skinned.formats[4] = WGPUVertexFormat_Float32x4;
    skinned.formats[5] = WGPUVertexFormat_Float32x4;
    gpu.solid_skinned = new_pipeline(skinned);
    Recipe skinned_caster = caster;
    skinned_caster.vertex = "vs_skinned_shadow";
    skinned_caster.stride = skinned.stride;
    skinned_caster.attributes = 6;
    skinned_caster.formats[4] = skinned.formats[4];
    skinned_caster.formats[5] = skinned.formats[5];
    gpu.shadow_skinned = new_pipeline(skinned_caster);
    Recipe lamp = caster;
    lamp.vertex = "vs_lamp";
    lamp.fragment = "fs_lamp";
    lamp.layout = gpu.lamp_casting;
    gpu.lamp = new_pipeline(lamp);
    lamp = skinned_caster;
    lamp.vertex = "vs_skinned_lamp";
    lamp.fragment = "fs_lamp";
    lamp.layout = gpu.lamp_casting;
    gpu.lamp_skinned = new_pipeline(lamp);
    /* Seen from the sun like a face of a lamp, but what glows casts its shadow too. */
    lamp.fragment = "fs_shadow";
    gpu.far_sun_skinned = new_pipeline(lamp);
    lamp = caster;
    lamp.vertex = "vs_lamp";
    lamp.layout = gpu.lamp_casting;
    gpu.far_sun = new_pipeline(lamp);
    Recipe sky = {"vs_full", "fs_sky", gpu.frame_only, SCENE_FORMAT, SAMPLES, 0, 0, 0, {0},
                  WGPUCullMode_Back, 1, 0, 0, 0};
    gpu.sky = new_pipeline(sky);
    Recipe post = {"vs_full", "fs_bright", gpu.textured, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.bright = new_pipeline(post);
    post.fragment = "fs_down";
    gpu.down = new_pipeline(post);
    post.fragment = "fs_up";
    post.blend = 2;
    gpu.up = new_pipeline(post);
    Recipe occlude = {"vs_full", "fs_occlude", gpu.occluding, OCCLUSION_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.occlude = new_pipeline(occlude);

    /* Seen from below too, and what is under it shows through. */
    Recipe water = mesh;
    water.vertex = "vs_water";
    water.fragment = "fs_water";
    water.layout = gpu.watery;
    water.cull = WGPUCullMode_None;
    water.depth_test = 2;
    water.blend = 1;
    gpu.water = new_pipeline(water);

    /* Adds reflections to the finished solid picture, reading a copy of it. */
    Recipe mirror = {"vs_full", "fs_mirror", gpu.watery, SCENE_FORMAT, SAMPLES, 0, 0, 0, {0},
                     WGPUCullMode_None, 0, 0, 2, 0, 0};
    gpu.mirror = new_pipeline(mirror);

    Recipe glass = mesh;
    glass.fragment = "fs_glass";
    glass.depth_test = 2;
    glass.blend = 1;
    gpu.glass = new_pipeline(glass);
    glass.vertex = skinned.vertex;
    glass.stride = skinned.stride;
    glass.attributes = skinned.attributes;
    glass.formats[4] = skinned.formats[4];
    glass.formats[5] = skinned.formats[5];
    gpu.glass_skinned = new_pipeline(glass);

    /* Particles are hidden by what is in front of them but hide nothing themselves. */
    Recipe speck = {"vs_speck", "fs_speck", gpu.casting, SCENE_FORMAT, SAMPLES, SPECK_FLOATS * 4, 4, 0,
                    {WGPUVertexFormat_Float32x4, WGPUVertexFormat_Float32x4, WGPUVertexFormat_Float32x4, WGPUVertexFormat_Float32x4},
                    WGPUCullMode_None, 1, 2, 3, 0, 1};
    gpu.speck = new_pipeline(speck);

    gpu.uniforms = gpu_new_buffer(UNIFORM_FLOATS * sizeof(float), WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    if (!gpu_new_target(&gpu.shadow_map, SHADOW_SIZE, SHADOW_SIZE, WGPUTextureFormat_Depth32Float, 1,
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
    gpu.shadow_sampler = wgpuDeviceCreateSampler(gpu.device, &sampler_descriptor);
    WGPUSamplerDescriptor smooth = sampler_descriptor;
    smooth.compare = WGPUCompareFunction_Undefined;
    gpu.smooth_sampler = wgpuDeviceCreateSampler(gpu.device, &smooth);
    WGPUSamplerDescriptor wrap = smooth;
    wrap.addressModeU = wrap.addressModeV = WGPUAddressMode_Repeat;
    wrap.mipmapFilter = WGPUMipmapFilterMode_Linear;
    wrap.maxAnisotropy = 8;
    gpu.wrap_sampler = wgpuDeviceCreateSampler(gpu.device, &wrap);
    WGPUSamplerDescriptor block = wrap;
    block.magFilter = block.minFilter = WGPUFilterMode_Nearest;
    block.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    block.maxAnisotropy = 1;
    gpu.block_sampler = wgpuDeviceCreateSampler(gpu.device, &block);
    /* Around the sides it goes on, over the top it does not. */
    WGPUSamplerDescriptor round = wrap;
    round.addressModeV = WGPUAddressMode_ClampToEdge;
    round.maxAnisotropy = 1;
    gpu.panorama_sampler = wgpuDeviceCreateSampler(gpu.device, &round);
    const uint8_t white[4] = {255, 255, 255, 255};
    const uint8_t level[4] = {128, 128, 255, 255};
    if (!gpu_upload(&gpu.flat, 1, 1, level)) return 0;
    if (!gpu_store_image(0, 1, 1, white)) return 0;
    if (!gpu_upload(&gpu.panorama, 1, 1, white)) return 0;

    if (!gpu_bounce_setup()) return 0;
    gpu.morph_bytes = 16;
    gpu.morphs = gpu_new_buffer(gpu.morph_bytes, WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst);
    if (!gpu.morphs) return 0;
    gpu.joint_capacity = 0;
    if (!gpu_fit_joints(FIRST_JOINTS * 16)) return 0;

    if (!new_views()) return 0;
    if (!gpu_new_target(&gpu.far_map, SHADOW_SIZE, SHADOW_SIZE, WGPUTextureFormat_Depth32Float, 1,
                    WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding)) return 0;
    if (!gpu_fit_lamps(1)) return 0;

    if (!bounce_pipelines(mesh) || !temporal_pipelines() || !exposure_pipeline() || !mist_pipelines() || !focus_pipelines() || !motion_pipelines(mesh)) return 0;

    return gpu.solid && gpu.shadow && gpu.solid_skinned && gpu.shadow_skinned && gpu.lamp && gpu.lamp_skinned && gpu.far_sun && gpu.far_sun_skinned && gpu.sky && gpu.speck && gpu.water && gpu.mirror && gpu.glass && gpu.glass_skinned && gpu.bright && gpu.down && gpu.up && gpu.occlude && gpu.frame_group && gpu.shadow_group && !gpu.failed;
}

static WGPUComputePipeline new_compute(const char *entry) {
    WGPUComputePipelineDescriptor descriptor = {0};
    descriptor.layout = gpu.tracing;
    descriptor.compute.module = gpu.module;
    descriptor.compute.entryPoint = gpu_text(entry);
    return wgpuDeviceCreateComputePipeline(gpu.device, &descriptor);
}

/* What fills the voxels around the camera and measures the light among them; the buffers
   exist already. */
static int bounce_pipelines(Recipe mesh) {
    WGPUBindGroupLayoutEntry write_entries[2] = {0};
    for (int i = 0; i < 2; i++) {
        write_entries[i].binding = (uint32_t)i;
        write_entries[i].visibility = WGPUShaderStage_Fragment;
        write_entries[i].buffer.type = WGPUBufferBindingType_Storage;
    }
    gpu.layouts[7] = new_layout(write_entries, 2);
    WGPUBindGroupLayoutEntry trace_entries[4] = {0};
    for (int i = 0; i < 4; i++) {
        trace_entries[i].binding = (uint32_t)i;
        trace_entries[i].visibility = WGPUShaderStage_Compute;
        trace_entries[i].buffer.type = i < 2 ? WGPUBufferBindingType_ReadOnlyStorage : WGPUBufferBindingType_Storage;
    }
    gpu.layouts[8] = new_layout(trace_entries, 4);

    WGPUBindGroupLayout filling[4] = {gpu.layouts[0], gpu.layouts[3], gpu.layouts[5], gpu.layouts[7]};
    WGPUPipelineLayoutDescriptor layout = {0};
    layout.bindGroupLayouts = filling;
    layout.bindGroupLayoutCount = 4;
    gpu.filling = wgpuDeviceCreatePipelineLayout(gpu.device, &layout);
    gpu.tracing = new_pipeline_layout(gpu.layouts[0], gpu.layouts[8], NULL);

    mesh.vertex = "vs_voxel";
    mesh.fragment = "fs_voxel";
    mesh.layout = gpu.filling;
    mesh.format = WGPUTextureFormat_R8Unorm;
    mesh.cull = WGPUCullMode_None;
    mesh.depth = 0;
    mesh.depth_test = 0;
    gpu.voxelize = new_pipeline(mesh);
    gpu.trace = new_compute("cs_trace");
    gpu.blend = new_compute("cs_blend");

    WGPUBindGroupEntry write[2] = {0};
    write[0].buffer = gpu.voxels;
    write[0].size = wgpuBufferGetSize(gpu.voxels);
    write[1].binding = 1;
    write[1].buffer = gpu.bricks;
    write[1].size = wgpuBufferGetSize(gpu.bricks);
    gpu.write_group = gpu_new_group(gpu.layouts[7], write, 2);
    WGPUBindGroupEntry read[4] = {0};
    WGPUBuffer buffers[4] = {gpu.voxels, gpu.bricks, gpu.rays, gpu.measured};
    for (int i = 0; i < 4; i++) {
        read[i].binding = (uint32_t)i;
        read[i].buffer = buffers[i];
        read[i].size = wgpuBufferGetSize(buffers[i]);
    }
    gpu.trace_group = gpu_new_group(gpu.layouts[8], read, 4);
    return gpu.voxelize && gpu.trace && gpu.blend && gpu.write_group && gpu.trace_group && !gpu.failed;
}

/* What turns the scene into a picture and gathers pictures over time. */
static int temporal_pipelines(void) {
    WGPUBindGroupLayoutEntry entries[4] = {0};
    for (int i = 0; i < 4; i++) {
        entries[i].binding = (uint32_t)i;
        entries[i].visibility = WGPUShaderStage_Fragment;
    }
    entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    entries[2].texture = entries[0].texture;
    entries[3].texture.sampleType = WGPUTextureSampleType_Depth;
    entries[3].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[3].texture.multisampled = 1;
    gpu.layouts[9] = new_layout(entries, 4);
    gpu.gathering = new_pipeline_layout(gpu.layouts[0], gpu.layouts[9], NULL);

    Recipe post = {"vs_full", "fs_present", gpu.textured, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.compose = new_pipeline(post);
    post.fragment = "fs_temporal";
    post.layout = gpu.gathering;
    gpu.temporal = new_pipeline(post);
    return gpu.compose && gpu.temporal && !gpu.failed;
}

/* What gathers the light in mist and lays it over the scene. */
static int mist_pipelines(void) {
    WGPUBindGroupLayoutEntry entries[2] = {0};
    for (int i = 0; i < 2; i++) {
        entries[i].binding = (uint32_t)i;
        entries[i].visibility = WGPUShaderStage_Fragment;
    }
    entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
    entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[0].texture.multisampled = 1;
    entries[1].texture.sampleType = WGPUTextureSampleType_Float;
    entries[1].texture.viewDimension = WGPUTextureViewDimension_2D;
    gpu.layouts[11] = new_layout(entries, 2);
    WGPUPipelineLayout gather = new_pipeline_layout(gpu.layouts[0], gpu.layouts[4], gpu.layouts[1]);
    WGPUPipelineLayout over = new_pipeline_layout(gpu.layouts[0], gpu.layouts[11], NULL);
    Recipe post = {"vs_full", "fs_mist", gather, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.mist = new_pipeline(post);
    post.fragment = "fs_mist_over";
    post.layout = over;
    post.blend = 4;
    gpu.mist_over = new_pipeline(post);
    wgpuPipelineLayoutRelease(gather);
    wgpuPipelineLayoutRelease(over);
    return gpu.mist && gpu.mist_over && !gpu.failed;
}

/* What blurs what is out of focus. The passes bind the depth and one picture, as the mist does. */
static int focus_pipelines(void) {
    WGPUPipelineLayout over = new_pipeline_layout(gpu.layouts[0], gpu.layouts[11], NULL);
    Recipe post = {"vs_full", "fs_focus_shrink", over, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.focus_shrink = new_pipeline(post);
    post.fragment = "fs_focus_far";
    gpu.focus_far = new_pipeline(post);
    post.fragment = "fs_focus_near";
    gpu.focus_near = new_pipeline(post);
    post.fragment = "fs_focus_over";
    post.blend = 4;
    gpu.focus_over = new_pipeline(post);
    post.fragment = "fs_focus_front";
    gpu.focus_front = new_pipeline(post);
    wgpuPipelineLayoutRelease(over);
    return gpu.focus_shrink && gpu.focus_far && gpu.focus_near && gpu.focus_over && gpu.focus_front && !gpu.failed;
}

/* What smears what moves along its way. */
static int motion_pipelines(Recipe mesh) {
    WGPUBindGroupLayoutEntry entries[4] = {0};
    for (int i = 0; i < 4; i++) {
        entries[i].binding = (uint32_t)i;
        entries[i].visibility = WGPUShaderStage_Fragment;
        entries[i].texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        entries[i].texture.viewDimension = WGPUTextureViewDimension_2D;
    }
    entries[0].texture.sampleType = WGPUTextureSampleType_Depth;
    entries[0].texture.multisampled = 1;
    gpu.layouts[12] = new_layout(entries, 4);
    Recipe moved = mesh;
    moved.vertex = "vs_moved";
    moved.fragment = "fs_moved";
    moved.layout = gpu.occluding;
    moved.samples = 1;
    moved.depth = moved.depth_test = 0;
    gpu.moved = new_pipeline(moved);
    moved.vertex = "vs_moved_skinned";
    moved.stride = RIGGED_FLOATS * 4;
    moved.attributes = 6;
    moved.formats[4] = WGPUVertexFormat_Float32x4;
    moved.formats[5] = WGPUVertexFormat_Float32x4;
    gpu.moved_skinned = new_pipeline(moved);
    WGPUPipelineLayout tiled = new_pipeline_layout(gpu.layouts[0], gpu.layouts[11], NULL);
    WGPUPipelineLayout smeared = new_pipeline_layout(gpu.layouts[0], gpu.layouts[12], NULL);
    Recipe post = {"vs_full", "fs_motion_tile", tiled, SCENE_FORMAT, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
    gpu.motion_tile = new_pipeline(post);
    post.fragment = "fs_motion";
    post.layout = smeared;
    gpu.motion = new_pipeline(post);
    wgpuPipelineLayoutRelease(tiled);
    wgpuPipelineLayoutRelease(smeared);
    return gpu.moved && gpu.moved_skinned && gpu.motion_tile && gpu.motion && !gpu.failed;
}

/* What measures how bright the scene is. */
static int exposure_pipeline(void) {
    WGPUBindGroupLayoutEntry entries[2] = {0};
    for (int i = 0; i < 2; i++) {
        entries[i].binding = (uint32_t)i;
        entries[i].visibility = WGPUShaderStage_Compute;
    }
    entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    entries[1].buffer.type = WGPUBufferBindingType_Storage;
    gpu.layouts[10] = new_layout(entries, 2);
    WGPUComputePipelineDescriptor descriptor = {0};
    descriptor.layout = new_pipeline_layout(gpu.layouts[0], gpu.layouts[10], NULL);
    descriptor.compute.module = gpu.module;
    descriptor.compute.entryPoint = gpu_text("cs_meter");
    gpu.metering = wgpuDeviceCreateComputePipeline(gpu.device, &descriptor);
    wgpuPipelineLayoutRelease(descriptor.layout);
    gpu.meter = gpu_new_buffer(4 * sizeof(float), WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc);
    return gpu.metering && gpu.meter && !gpu.failed;
}

Output *gpu_output_for(WGPUTextureFormat format) {
    for (int i = 0; i < 2; i++) {
        Output *out = &gpu.outputs[i];
        if (out->present && out->format == format) return out;
        if (out->present) continue;
        Recipe present = {"vs_full", "fs_copy", gpu.textured, format, 1, 0, 0, 0, {0}, WGPUCullMode_None, 0, 0, 0, 0};
        Recipe overlay = {"vs_overlay", "fs_overlay", gpu.frame_only, format, 1, OVERLAY_FLOATS * 4, 2, 0,
                          {WGPUVertexFormat_Float32x2, WGPUVertexFormat_Float32x4},
                          WGPUCullMode_None, 0, 0, 1, 0};
        out->format = format;
        out->present = new_pipeline(present);
        out->overlay = new_pipeline(overlay);
        return out->present && out->overlay ? out : NULL;
    }
    return NULL;
}

static WGPUBindGroup post_group(WGPUTextureView first, WGPUTextureView second, WGPUTextureView third) {
    WGPUBindGroupEntry entries[4] = {0};
    entries[0].textureView = first;
    entries[1].binding = 1;
    entries[1].sampler = gpu.smooth_sampler;
    entries[2].binding = 2;
    entries[2].textureView = second;
    entries[3].binding = 3;
    entries[3].textureView = third;
    return gpu_new_group(gpu.layouts[2], entries, 4);
}

int gpu_resize(uint32_t w, uint32_t h) {
    if (gpu.width == w && gpu.height == h) return 1;
    gpu_drop_target(&gpu.color);
    gpu_drop_target(&gpu.depth);
    gpu_drop_target(&gpu.resolved);
    gpu_drop_target(&gpu.occlusion);
    gpu_drop_target(&gpu.behind);
    gpu_drop_target(&gpu.composed);
    gpu_drop_target(&gpu.mist_target);
    RELEASE(BindGroup, gpu.mist_group);
    gpu_drop_target(&gpu.focus_small);
    gpu_drop_target(&gpu.focus_soft);
    gpu_drop_target(&gpu.focus_close);
    for (int i = 0; i < 4; i++) RELEASE(BindGroup, gpu.focus_groups[i]);
    gpu_drop_target(&gpu.velocity);
    gpu_drop_target(&gpu.widest);
    RELEASE(BindGroup, gpu.tile_group);
    RELEASE(BindGroup, gpu.motion_group);
    for (int i = 0; i < 2; i++) {
        gpu_drop_target(&gpu.history[i]);
        RELEASE(BindGroup, gpu.temporal_groups[i]);
        RELEASE(BindGroup, gpu.copy_groups[i]);
    }
    gpu.gathered = 0;
    RELEASE(BindGroup, gpu.behind_group);
    RELEASE(BindGroup, gpu.meter_group);
    RELEASE(BindGroup, gpu.occlude_group);
    RELEASE(BindGroup, gpu.present_group);
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        gpu_drop_target(&gpu.bloom[i]);
        RELEASE(BindGroup, gpu.down_groups[i]);
        RELEASE(BindGroup, gpu.up_groups[i]);
    }
    gpu.width = gpu.height = 0;

    WGPUTextureUsage sampled = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    if (!gpu_new_target(&gpu.color, w, h, SCENE_FORMAT, SAMPLES, WGPUTextureUsage_RenderAttachment)) return 0;
    if (!gpu_new_target(&gpu.depth, w, h, WGPUTextureFormat_Depth32Float, SAMPLES, sampled)) return 0;
    /* Soft shading needs no fine detail, so it is worked out at half size. */
    if (!gpu_new_target(&gpu.occlusion, w / 2 ? w / 2 : 1, h / 2 ? h / 2 : 1, OCCLUSION_FORMAT, 1, sampled)) return 0;
    if (!gpu_new_target(&gpu.resolved, w, h, SCENE_FORMAT, 1, sampled | WGPUTextureUsage_CopySrc)) return 0;
    if (!gpu_new_target(&gpu.behind, w, h, SCENE_FORMAT, 1,
                        WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst)) return 0;
    if (!gpu_new_target(&gpu.composed, w, h, SCENE_FORMAT, 1, sampled)) return 0;
    for (int i = 0; i < 2; i++)
        if (!gpu_new_target(&gpu.history[i], w, h, SCENE_FORMAT, 1, sampled)) return 0;
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        uint32_t bw = w >> (i + 1), bh = h >> (i + 1);
        if (!gpu_new_target(&gpu.bloom[i], bw ? bw : 1, bh ? bh : 1, SCENE_FORMAT, 1, sampled)) return 0;
    }
    /* A pass may not read the texture it writes, so unused slots take the scene. */
    for (int i = 0; i < BLOOM_LEVELS; i++) {
        gpu.down_groups[i] = post_group(i ? gpu.bloom[i - 1].view : gpu.resolved.view, gpu.resolved.view, gpu.resolved.view);
        if (i + 1 < BLOOM_LEVELS) gpu.up_groups[i] = post_group(gpu.bloom[i + 1].view, gpu.resolved.view, gpu.resolved.view);
    }
    gpu.present_group = post_group(gpu.resolved.view, gpu.bloom[0].view, gpu.occlusion.view);
    if (!gpu_new_target(&gpu.mist_target, w / 2 ? w / 2 : 1, h / 2 ? h / 2 : 1, SCENE_FORMAT, 1, sampled)) return 0;
    WGPUBindGroupEntry misty[2] = {0};
    misty[0].textureView = gpu.depth.view;
    misty[1].binding = 1;
    misty[1].textureView = gpu.mist_target.view;
    gpu.mist_group = gpu_new_group(gpu.layouts[11], misty, 2);
    Target *halves[3] = {&gpu.focus_small, &gpu.focus_soft, &gpu.focus_close};
    for (int i = 0; i < 3; i++)
        if (!gpu_new_target(halves[i], w / 2 ? w / 2 : 1, h / 2 ? h / 2 : 1, SCENE_FORMAT, 1, sampled)) return 0;
    WGPUTextureView pictures[4] = {gpu.focus_small.view, gpu.focus_soft.view, gpu.focus_close.view, gpu.resolved.view};
    for (int i = 0; i < 4; i++) {
        misty[1].textureView = pictures[i];
        gpu.focus_groups[i] = gpu_new_group(gpu.layouts[11], misty, 2);
        if (!gpu.focus_groups[i]) return 0;
    }
    uint32_t side = h / 36 > 16 ? h / 36 : 16;
    if (!gpu_new_target(&gpu.velocity, w, h, SCENE_FORMAT, 1, sampled)) return 0;
    if (!gpu_new_target(&gpu.widest, (w + side - 1) / side, (h + side - 1) / side, SCENE_FORMAT, 1, sampled)) return 0;
    misty[1].textureView = gpu.velocity.view;
    gpu.tile_group = gpu_new_group(gpu.layouts[11], misty, 2);
    WGPUBindGroupEntry smearing[4] = {0};
    WGPUTextureView smeared[4] = {gpu.depth.view, gpu.velocity.view, gpu.behind.view, gpu.widest.view};
    for (int i = 0; i < 4; i++) {
        smearing[i].binding = (uint32_t)i;
        smearing[i].textureView = smeared[i];
    }
    gpu.motion_group = gpu_new_group(gpu.layouts[12], smearing, 4);
    if (!gpu.tile_group || !gpu.motion_group) return 0;
    WGPUBindGroupEntry metered[2] = {0};
    metered[0].textureView = gpu.resolved.view;
    metered[1].binding = 1;
    metered[1].buffer = gpu.meter;
    metered[1].size = 4 * sizeof(float);
    gpu.meter_group = gpu_new_group(gpu.layouts[10], metered, 2);
    WGPUBindGroupEntry depth_binding = {0};
    depth_binding.textureView = gpu.depth.view;
    gpu.occlude_group = gpu_new_group(gpu.layouts[4], &depth_binding, 1);
    WGPUBindGroupEntry behind_bindings[3] = {0};
    behind_bindings[0].textureView = gpu.behind.view;
    behind_bindings[1].binding = 1;
    behind_bindings[1].sampler = gpu.smooth_sampler;
    behind_bindings[2].binding = 2;
    behind_bindings[2].textureView = gpu.depth.view;
    gpu.behind_group = gpu_new_group(gpu.layouts[6], behind_bindings, 3);
    for (int i = 0; i < 2; i++) {
        WGPUBindGroupEntry gather[4] = {0};
        gather[0].textureView = gpu.composed.view;
        gather[1].binding = 1;
        gather[1].sampler = gpu.smooth_sampler;
        gather[2].binding = 2;
        gather[2].textureView = gpu.history[!i].view;
        gather[3].binding = 3;
        gather[3].textureView = gpu.depth.view;
        gpu.temporal_groups[i] = gpu_new_group(gpu.layouts[9], gather, 4);
        gpu.copy_groups[i] = post_group(gpu.history[i].view, gpu.composed.view, gpu.composed.view);
        if (!gpu.temporal_groups[i] || !gpu.copy_groups[i]) return 0;
    }
    if (!gpu.present_group || !gpu.mist_group || !gpu.meter_group || !gpu.occlude_group || !gpu.behind_group || gpu.failed) return 0;
    gpu.width = w;
    gpu.height = h;
    return 1;
}
