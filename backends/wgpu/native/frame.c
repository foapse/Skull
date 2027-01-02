#include "gpu.h"

static int upload(Stream *stream, const float *data, size_t floats) {
    uint64_t bytes = (uint64_t)floats * sizeof(float);
    if (!bytes) return 1;
    if (bytes > stream->capacity) {
        RELEASE(Buffer, stream->buffer);
        stream->capacity = (bytes + bytes / 2 + 3) & ~(uint64_t)3;
        stream->buffer = gpu_new_buffer(stream->capacity, WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
        if (!stream->buffer || gpu.failed) { stream->capacity = 0; return 0; }
    }
    wgpuQueueWriteBuffer(gpu.queue, stream->buffer, 0, data, bytes);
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

void gpu_draw_batch(WGPURenderPassEncoder pass, const uint32_t *batch, WGPURenderPipeline plain,
                    WGPURenderPipeline skinned) {
    const Mesh *mesh = &gpu.meshes[MESH_OF(batch[0])];
    wgpuRenderPassEncoderSetPipeline(pass, mesh->skinned ? skinned : plain);
    uint32_t id = batch[1];
    WGPUBindGroup image = id < MAX_TEXTURES && gpu.images[id].group ? gpu.images[id].group : gpu.images[0].group;
    wgpuRenderPassEncoderSetBindGroup(pass, 1, image, 0, NULL);
    wgpuRenderPassEncoderSetVertexBuffer(pass, 0, mesh->buffer, 0, WGPU_WHOLE_SIZE);
    wgpuRenderPassEncoderDraw(pass, mesh->count, batch[3], 0, batch[2]);
}

static void draw_batches(WGPURenderPassEncoder pass, const Job *job, WGPURenderPipeline plain,
                         WGPURenderPipeline skinned) {
    wgpuRenderPassEncoderSetVertexBuffer(pass, 1, gpu.instances.buffer, 0, WGPU_WHOLE_SIZE);
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS)
        if (job->batches[i] != WATER_MESH && !(job->batches[i] & (GLASS_FLAG | SPECK_FLAG)))
            gpu_draw_batch(pass, job->batches + i, plain, skinned);
}

/* Depth as seen through the matrix in `slot`, of everything or of what `lamp` reaches if that is
   not negative. */
static void encode_view(WGPUCommandEncoder encoder, const Job *job, WGPUTextureView target, uint32_t slot,
                        int lamp, WGPURenderPipeline plain, WGPURenderPipeline skinned) {
    WGPURenderPassDepthStencilAttachment depth = depth_attachment(target);
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.depthStencilAttachment = &depth;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    if (job->batch_words) {
        uint32_t offset = slot * FACE_STRIDE;
        wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
        wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.face_group, 1, &offset);
        if (lamp < 0) {
            draw_batches(pass, job, plain, skinned);
        } else {
            wgpuRenderPassEncoderSetVertexBuffer(pass, 1, gpu.instances.buffer, 0, WGPU_WHOLE_SIZE);
            for (size_t i = 0; i + LAMP_WORDS <= job->lamp_words; i += LAMP_WORDS)
                if (job->lamp_batches[i] == (uint32_t)lamp)
                    gpu_draw_batch(pass, job->lamp_batches + i + 1, plain, skinned);
        }
    }
    finish_pass(pass);
}

static void keep_picture(WGPUCommandEncoder encoder) {
    WGPUTexelCopyTextureInfo from = {0}, to = {0};
    from.texture = gpu.resolved.texture;
    to.texture = gpu.behind.texture;
    from.aspect = to.aspect = WGPUTextureAspect_All;
    WGPUExtent3D size = {gpu.width, gpu.height, 1};
    wgpuCommandEncoderCopyTextureToTexture(encoder, &from, &to, &size);
}

/* Everything a pass that reads the picture drawn so far binds. */
static void bind_behind(WGPURenderPassEncoder pass) {
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, gpu.images[0].group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.shadow_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 3, gpu.behind_group, 0, NULL);
}

static void encode_scene(WGPUCommandEncoder encoder, const Job *job) {
    const float *u = job->uniforms;
    int space = u[44] > 0.5f;

    WGPURenderPassDepthStencilAttachment depth = depth_attachment(gpu.shadow_map.view);
    WGPURenderPassDescriptor shadow_pass = {0};
    shadow_pass.depthStencilAttachment = &depth;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &shadow_pass);
    if (space && job->batch_words) {
        wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
        draw_batches(pass, job, gpu.shadow, gpu.shadow_skinned);
    }
    finish_pass(pass);

    if (space && u[FAR_FLAG] > 0.5f)
        encode_view(encoder, job, gpu.far_map.view, FAR_SLOT, -1, gpu.far_sun, gpu.far_sun_skinned);
    for (uint32_t face = 0; space && face < job->face_floats / 16; face++)
        encode_view(encoder, job, gpu.lamp_faces[face], face, (int)(face / 6), gpu.lamp, gpu.lamp_skinned);

    int wet = 0;
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS)
        if (job->batches[i] == WATER_MESH) wet = 1;
    WGPURenderPassColorAttachment color = color_attachment(gpu.color.view);
    color.resolveTarget = gpu.resolved.view;
    color.clearValue.r = u[40];
    color.clearValue.g = u[41];
    color.clearValue.b = u[42];
    depth = depth_attachment(gpu.depth.view);
    WGPURenderPassDescriptor main_pass = {0};
    main_pass.colorAttachmentCount = 1;
    main_pass.colorAttachments = &color;
    main_pass.depthStencilAttachment = &depth;
    pass = wgpuCommandEncoderBeginRenderPass(encoder, &main_pass);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    if (space) {
        wgpuRenderPassEncoderSetPipeline(pass, gpu.sky);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    }
    if (job->batch_words) {
        wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.shadow_group, 0, NULL);
        draw_batches(pass, job, gpu.solid, gpu.solid_skinned);
    }
    finish_pass(pass);

    /* What follows draws over the solid picture. */
    color.loadOp = WGPULoadOp_Load;
    if (space && job->batch_words) {
        keep_picture(encoder);
        WGPURenderPassDescriptor mirror_pass = main_pass;
        mirror_pass.depthStencilAttachment = NULL;
        pass = wgpuCommandEncoderBeginRenderPass(encoder, &mirror_pass);
        bind_behind(pass);
        wgpuRenderPassEncoderSetPipeline(pass, gpu.mirror);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
        finish_pass(pass);
    }
    /* Water looks at what is behind it, so that has to be finished and copied first. */
    if (wet) keep_picture(encoder);
    color.storeOp = WGPUStoreOp_Discard;
    depth.depthLoadOp = WGPULoadOp_Undefined;
    depth.depthStoreOp = WGPUStoreOp_Undefined;
    depth.depthReadOnly = 1;
    pass = wgpuCommandEncoderBeginRenderPass(encoder, &main_pass);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.shadow_group, 0, NULL);
    if (job->batch_words) wgpuRenderPassEncoderSetVertexBuffer(pass, 1, gpu.instances.buffer, 0, WGPU_WHOLE_SIZE);
    if (wet) {
        bind_behind(pass);
        for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS)
            if (job->batches[i] == WATER_MESH) gpu_draw_batch(pass, job->batches + i, gpu.water, gpu.water);
    }
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS)
        if (job->batches[i] & GLASS_FLAG) gpu_draw_batch(pass, job->batches + i, gpu.glass, gpu.glass_skinned);
    uint32_t specks = (uint32_t)(job->speck_floats / SPECK_FLOATS);
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS) {
        const uint32_t *batch = job->batches + i;
        if (!(batch[0] & SPECK_FLAG) || batch[2] + batch[3] > specks) continue;
        wgpuRenderPassEncoderSetPipeline(pass, gpu.speck);
        WGPUBindGroup image = batch[1] < MAX_TEXTURES && gpu.images[batch[1]].group ? gpu.images[batch[1]].group : gpu.images[0].group;
        wgpuRenderPassEncoderSetBindGroup(pass, 1, image, 0, NULL);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, gpu.specks.buffer, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, 6, batch[3], 0, batch[2]);
    }
    finish_pass(pass);
}

void gpu_post_pass(WGPUCommandEncoder encoder, WGPURenderPipeline pipeline, WGPUBindGroup group,
                   WGPUTextureView target, WGPULoadOp load) {
    WGPURenderPassColorAttachment color = color_attachment(target);
    color.loadOp = load;
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, group, 0, NULL);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    finish_pass(pass);
}

/* Darkens corners and contacts, worked out from the depth of the scene. */
static void encode_occlusion(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[44] <= 0.5f) return;
    gpu_post_pass(encoder, gpu.occlude, gpu.occlude_group, gpu.occlusion.view, WGPULoadOp_Clear);
}

/* Lays the mist, if there is any, over the finished scene. */
static void encode_mist(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[LIT] <= 0.5f || job->uniforms[MISTS] < 0.5f) return;
    WGPURenderPassColorAttachment color = color_attachment(gpu.mist_target.view);
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    wgpuRenderPassEncoderSetPipeline(pass, gpu.mist);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, gpu.occlude_group, 0, NULL);
    wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.shadow_group, 0, NULL);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    finish_pass(pass);
    gpu_post_pass(encoder, gpu.mist_over, gpu.mist_group, gpu.resolved.view, WGPULoadOp_Load);
}

/* Blurs what is out of focus, if the level asks for a focus. */
static void encode_focus(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[LIT] <= 0.5f || job->uniforms[FOCUS] <= 0.0f) return;
    gpu_post_pass(encoder, gpu.focus_shrink, gpu.focus_groups[3], gpu.focus_small.view, WGPULoadOp_Clear);
    gpu_post_pass(encoder, gpu.focus_far, gpu.focus_groups[0], gpu.focus_soft.view, WGPULoadOp_Clear);
    gpu_post_pass(encoder, gpu.focus_near, gpu.focus_groups[0], gpu.focus_close.view, WGPULoadOp_Clear);
    gpu_post_pass(encoder, gpu.focus_over, gpu.focus_groups[1], gpu.resolved.view, WGPULoadOp_Load);
    gpu_post_pass(encoder, gpu.focus_front, gpu.focus_groups[2], gpu.resolved.view, WGPULoadOp_Load);
}

/* Smears what moved, if the level asks for it: first where the moving things went, then the
   most of each tile, then the scene from a copy of itself. */
static void encode_motion(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[LIT] <= 0.5f || job->uniforms[MOTION] <= 0.0f) return;
    WGPURenderPassColorAttachment color = color_attachment(gpu.velocity.view);
    color.clearValue.a = 0.0;
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    if (job->moved_words) {
        wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, gpu.occlude_group, 0, NULL);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 1, gpu.movers.buffer, 0, WGPU_WHOLE_SIZE);
        for (size_t i = 0; i + BATCH_WORDS <= job->moved_words; i += BATCH_WORDS) {
            const uint32_t *batch = job->moved_batches + i;
            const Mesh *mesh = &gpu.meshes[batch[0]];
            wgpuRenderPassEncoderSetPipeline(pass, mesh->skinned ? gpu.moved_skinned : gpu.moved);
            wgpuRenderPassEncoderSetVertexBuffer(pass, 0, mesh->buffer, 0, WGPU_WHOLE_SIZE);
            wgpuRenderPassEncoderDraw(pass, mesh->count, batch[3], 0, batch[2]);
        }
    }
    finish_pass(pass);
    keep_picture(encoder);
    gpu_post_pass(encoder, gpu.motion_tile, gpu.tile_group, gpu.widest.view, WGPULoadOp_Clear);
    gpu_post_pass(encoder, gpu.motion, gpu.motion_group, gpu.resolved.view, WGPULoadOp_Load);
}

/* Measures the scene and hands the exposure to the pass that puts the picture together. */
static void encode_exposure(WGPUCommandEncoder encoder, const Job *job) {
    if (job->uniforms[LIT] <= 0.5f || job->uniforms[EXPOSURE] > 0.0f) return;
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, NULL);
    wgpuComputePassEncoderSetPipeline(pass, gpu.metering);
    wgpuComputePassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuComputePassEncoderSetBindGroup(pass, 1, gpu.meter_group, 0, NULL);
    wgpuComputePassEncoderDispatchWorkgroups(pass, 1, 1, 1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    wgpuCommandEncoderCopyBufferToBuffer(encoder, gpu.meter, 0, gpu.uniforms, ADAPTED * sizeof(float), sizeof(float));
}

/* Shrinks the bright parts level by level, then adds them back up into the largest one. */
static void encode_bloom(WGPUCommandEncoder encoder) {
    for (int i = 0; i < BLOOM_LEVELS; i++)
        gpu_post_pass(encoder, i ? gpu.down : gpu.bright, gpu.down_groups[i], gpu.bloom[i].view, WGPULoadOp_Clear);
    for (int i = BLOOM_LEVELS - 2; i >= 0; i--)
        gpu_post_pass(encoder, gpu.up, gpu.up_groups[i], gpu.bloom[i].view, WGPULoadOp_Load);
}

static void encode_output(WGPUCommandEncoder encoder, const Job *job, const Output *out, WGPUTextureView view) {
    WGPURenderPassColorAttachment color = color_attachment(view);
    WGPURenderPassDescriptor descriptor = {0};
    descriptor.colorAttachmentCount = 1;
    descriptor.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuRenderPassEncoderSetPipeline(pass, out->present);
    wgpuRenderPassEncoderSetBindGroup(pass, 1, gpu.copy_groups[gpu.latest], 0, NULL);
    const float *u = job->uniforms;
    wgpuRenderPassEncoderSetViewport(pass, u[SCENE_LEFT], u[SCENE_TOP], u[SCENE_WIDTH], u[SCENE_HEIGHT], 0, 1);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    uint32_t count = (uint32_t)(job->overlay_floats / OVERLAY_FLOATS);
    if (count) {
        wgpuRenderPassEncoderSetViewport(pass, 0, 0, (float)job->width, (float)job->height, 0, 1);
        wgpuRenderPassEncoderSetPipeline(pass, out->overlay);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, gpu.overlay.buffer, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderDraw(pass, count, 1, 0, 0);
    }
    finish_pass(pass);
}

static void submit(WGPUCommandEncoder encoder) {
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, NULL);
    wgpuQueueSubmit(gpu.queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);
}

/* Everything up to the gathered picture, which the caller still has to show and submit. */
static WGPUCommandEncoder encode_picture(const Job *job, int offline) {
    int count = gpu_temporal_samples(job, offline);
    WGPUCommandEncoder encoder = NULL;
    for (int n = 0; n < count; n++) {
        if (encoder) submit(encoder);
        gpu_temporal_step(job, n, count);
        encoder = wgpuDeviceCreateCommandEncoder(gpu.device, NULL);
        if (!n) gpu_encode_bounce(encoder, job);
        encode_scene(encoder, job);
        encode_mist(encoder, job);
        encode_focus(encoder, job);
        encode_motion(encoder, job);
        encode_exposure(encoder, job);
        encode_occlusion(encoder, job);
        encode_bloom(encoder);
        gpu_encode_temporal(encoder);
    }
    return encoder;
}

static int ensure_ready(const uint8_t *shader, size_t shader_len) {
    if (gpu.ready) return 0;
    if (!gpu.device && !gpu_request_device()) return 2;
    if (!gpu_setup(shader, shader_len)) return 3;
    gpu.ready = 1;
    return 0;
}

static int prepare(const Job *job) {
    if (job->uniform_len != UNIFORM_FLOATS || !job->width || !job->height ||
        job->width > 8192 || job->height > 8192 || job->face_floats > LAMP_FACES * 16) return 1;
    const float *u = job->uniforms;
    if (!(u[SCENE_LEFT] >= 0 && u[SCENE_TOP] >= 0 && u[SCENE_WIDTH] >= 1 && u[SCENE_HEIGHT] >= 1 &&
          u[SCENE_LEFT] + u[SCENE_WIDTH] <= job->width && u[SCENE_TOP] + u[SCENE_HEIGHT] <= job->height)) return 1;
    int code = ensure_ready(job->shader, job->shader_len);
    if (code) return code;
    size_t count = job->instance_floats / INSTANCE_FLOATS;
    for (size_t i = 0; i + BATCH_WORDS <= job->batch_words; i += BATCH_WORDS) {
        /* Particles are counted in their own buffer, and checked where they are drawn. */
        if (job->batches[i] & SPECK_FLAG) continue;
        uint32_t mesh = MESH_OF(job->batches[i]);
        if (mesh >= MAX_MESHES || !gpu.meshes[mesh].buffer) return 9;
        if ((uint64_t)job->batches[i + 2] + job->batches[i + 3] > count) return 1;
    }
    for (size_t i = 0; i + LAMP_WORDS <= job->lamp_words; i += LAMP_WORDS) {
        const uint32_t *batch = job->lamp_batches + i + 1;
        if (batch[0] >= MAX_MESHES || !gpu.meshes[batch[0]].buffer) return 9;
        if ((uint64_t)batch[2] + batch[3] > count) return 1;
    }
    for (size_t i = 0; i + BATCH_WORDS <= job->bounce_words; i += BATCH_WORDS) {
        const uint32_t *batch = job->bounce_batches + i;
        if (batch[0] >= MAX_MESHES || !gpu.meshes[batch[0]].buffer) return 9;
        if ((uint64_t)batch[2] + batch[3] > count) return 1;
    }
    gpu.failed = 0;
    if (!gpu_resize((uint32_t)u[SCENE_WIDTH], (uint32_t)u[SCENE_HEIGHT])) return 4;
    if (!upload(&gpu.instances, job->instances, job->instance_floats)) return 5;
    if (!upload(&gpu.overlay, job->overlay, job->overlay_floats)) return 5;
    if (!upload(&gpu.specks, job->specks, job->speck_floats)) return 5;
    for (size_t i = 0; i + BATCH_WORDS <= job->moved_words; i += BATCH_WORDS) {
        const uint32_t *batch = job->moved_batches + i;
        if (batch[0] >= MAX_MESHES || !gpu.meshes[batch[0]].buffer) return 9;
        if ((uint64_t)batch[2] + batch[3] > job->moved_floats / INSTANCE_FLOATS) return 1;
    }
    if (!upload(&gpu.movers, job->moved, job->moved_floats)) return 5;
    for (size_t face = 0; face < job->face_floats / 16; face++)
        wgpuQueueWriteBuffer(gpu.queue, gpu.face_buffer, face * FACE_STRIDE, job->faces + face * 16, 16 * sizeof(float));
    if (!gpu_fit_joints(job->joint_floats)) return 5;
    if (!gpu_fit_lamps((uint32_t)(job->face_floats / (6 * 16)))) return 4;
    if (job->joint_floats)
        wgpuQueueWriteBuffer(gpu.queue, gpu.joints, 0, job->joints, job->joint_floats * sizeof(float));
    wgpuQueueWriteBuffer(gpu.queue, gpu.uniforms, 0, job->uniforms, UNIFORM_FLOATS * sizeof(float));
    wgpuQueueWriteBuffer(gpu.queue, gpu.face_buffer, FAR_SLOT * FACE_STRIDE, job->uniforms + FAR_MATRIX,
                         16 * sizeof(float));
    return 0;
}

static int store_mesh(const uint8_t *shader, size_t shader_len, uint32_t id, const float *verts, size_t floats,
                      uint32_t stride) {
    if (id >= MAX_MESHES || !floats || floats % stride) return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    Mesh *mesh = &gpu.meshes[id];
    RELEASE(Buffer, mesh->buffer);
    mesh->buffer = gpu_new_buffer((uint64_t)floats * sizeof(float), WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst);
    if (!mesh->buffer) return 5;
    wgpuQueueWriteBuffer(gpu.queue, mesh->buffer, 0, verts, floats * sizeof(float));
    mesh->count = (uint32_t)(floats / stride);
    mesh->skinned = stride == RIGGED_FLOATS;
    return 0;
}

int32_t skull_wgpu_mesh(const uint8_t *shader, size_t shader_len, uint32_t id, const float *verts, size_t floats) {
    return store_mesh(shader, shader_len, id, verts, floats, VERTEX_FLOATS);
}

int32_t skull_wgpu_skinned(const uint8_t *shader, size_t shader_len, uint32_t id, const float *verts, size_t floats) {
    return store_mesh(shader, shader_len, id, verts, floats, RIGGED_FLOATS);
}

int32_t skull_wgpu_texture(const uint8_t *shader, size_t shader_len, uint32_t id, uint32_t w, uint32_t h,
                           const uint8_t *pixels, size_t pixels_len) {
    if (!id || id >= MAX_TEXTURES || !w || !h || w > 8192 || h > 8192 || pixels_len < (size_t)w * h * 4)
        return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    gpu.failed = 0;
    if (!gpu_store_image(id, w, h, pixels)) return 5;
    return gpu.failed ? 7 : 0;
}

int32_t skull_wgpu_panorama(const uint8_t *shader, size_t shader_len, uint32_t w, uint32_t h, const uint8_t *pixels,
                            size_t pixels_len) {
    if (!w || !h || w > 8192 || h > 8192 || pixels_len < (size_t)w * h * 4) return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    gpu.failed = 0;
    if (!gpu_set_panorama(w, h, pixels)) return 5;
    return gpu.failed ? 7 : 0;
}

int32_t skull_wgpu_morphs(const uint8_t *shader, size_t shader_len, const float *data, size_t floats) {
    if (floats % 4) return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    gpu.failed = 0;
    if (!gpu_set_morphs(data, floats)) return 5;
    return gpu.failed ? 7 : 0;
}

int32_t skull_wgpu_detail(const uint8_t *shader, size_t shader_len, uint32_t id, uint32_t kind, uint32_t w, uint32_t h,
                          const uint8_t *pixels, size_t pixels_len) {
    if (!id || id >= MAX_TEXTURES || kind < 1 || kind > 3 || !w || !h || w > 8192 || h > 8192 || pixels_len < (size_t)w * h * 4)
        return 1;
    int code = ensure_ready(shader, shader_len);
    if (code) return code;
    gpu.failed = 0;
    if (!gpu_store_detail(id, kind, w, h, pixels)) return 5;
    return gpu.failed ? 7 : 0;
}

static int read_back(uint8_t *out) {
    int state = 0;
    size_t bytes = (size_t)gpu.row_bytes * gpu.picture_height;
    WGPUBufferMapCallbackInfo info = {0};
    info.mode = WGPUCallbackMode_AllowProcessEvents;
    info.callback = gpu_on_map;
    info.userdata1 = &state;
    wgpuBufferMapAsync(gpu.readback, WGPUMapMode_Read, 0, bytes, info);
    wgpuDevicePoll(gpu.device, 1, NULL);
    wgpuInstanceProcessEvents(gpu.instance);
    if (state != 1) return 0;
    const uint8_t *data = wgpuBufferGetConstMappedRange(gpu.readback, 0, bytes);
    if (!data) return 0;
    size_t row = (size_t)gpu.picture_width * 4;
    for (uint32_t y = 0; y < gpu.picture_height; y++)
        memcpy(out + y * row, data + (size_t)y * gpu.row_bytes, row);
    wgpuBufferUnmap(gpu.readback);
    return 1;
}

int32_t skull_wgpu_draw(const uint8_t *shader, size_t shader_len, const float *instances, size_t instance_floats,
                        const uint32_t *batches, size_t batch_words, const uint32_t *lamp_batches, size_t lamp_words, const float *uniforms, size_t uniform_len,
                        const float *overlay, size_t overlay_floats, const float *joints, size_t joint_floats,
                        const float *specks, size_t speck_floats, const float *faces, size_t face_floats, const uint32_t *bounce, size_t bounce_words, const float *moved, size_t moved_floats,
                        const uint32_t *moved_batches, size_t moved_words,
                        uint32_t w, uint32_t h, uint8_t *pixels, size_t pixels_len) {
    Job job = {shader, shader_len, instances, instance_floats, batches, batch_words, lamp_batches, lamp_words,
               uniforms, uniform_len, overlay, overlay_floats, joints, joint_floats, specks, speck_floats, faces, face_floats,
               bounce, bounce_words, moved, moved_floats, moved_batches, moved_words, w, h};
    if (pixels_len < (size_t)w * h * 4) return 1;
    int code = prepare(&job);
    if (code) return code;
    Output *out = gpu_output_for(PICTURE_FORMAT);
    if (!out) return 3;
    if (!gpu.picture.view || !gpu.readback || w != gpu.picture_width || h != gpu.picture_height) {
        gpu_drop_target(&gpu.picture);
        RELEASE(Buffer, gpu.readback);
        if (!gpu_new_target(&gpu.picture, w, h, PICTURE_FORMAT, 1,
                        WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc)) return 4;
        gpu.row_bytes = (w * 4 + 255) & ~255u;
        gpu.readback = gpu_new_buffer((uint64_t)gpu.row_bytes * h, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
        if (!gpu.readback) return 4;
        gpu.picture_width = w;
        gpu.picture_height = h;
    }

    WGPUCommandEncoder encoder = encode_picture(&job, 1);
    encode_output(encoder, &job, out, gpu.picture.view);
    WGPUTexelCopyTextureInfo from = {0};
    from.texture = gpu.picture.texture;
    from.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo to = {0};
    to.buffer = gpu.readback;
    to.layout.bytesPerRow = gpu.row_bytes;
    to.layout.rowsPerImage = h;
    WGPUExtent3D size = {w, h, 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &from, &to, &size);
    submit(encoder);

    if (!read_back(pixels)) return 6;
    return gpu.failed ? 7 : 0;
}

static int attach_window(uint64_t window) {
    if (gpu.surface && gpu.window == window) return 1;
    RELEASE(Surface, gpu.surface);
    WGPUSurfaceSourceWindowsHWND source = {0};
    source.chain.sType = WGPUSType_SurfaceSourceWindowsHWND;
    source.hinstance = GetModuleHandleW(NULL);
    source.hwnd = (void *)(uintptr_t)window;
    WGPUSurfaceDescriptor descriptor = {0};
    descriptor.nextInChain = &source.chain;
    gpu.surface = wgpuInstanceCreateSurface(gpu.instance, &descriptor);
    if (!gpu.surface) return 0;
    gpu.window = window;
    gpu.surface_width = gpu.surface_height = 0;

    WGPUSurfaceCapabilities can = {0};
    if (wgpuSurfaceGetCapabilities(gpu.surface, gpu.adapter, &can) != WGPUStatus_Success || !can.formatCount)
        return 0;
    /* The shaders already write display values, so an sRGB surface would brighten them twice. */
    gpu.surface_format = can.formats[0];
    for (size_t i = 0; i < can.formatCount; i++) {
        if (can.formats[i] == WGPUTextureFormat_BGRA8Unorm || can.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
            gpu.surface_format = can.formats[i];
            break;
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(can);
    return 1;
}

static void configure(uint32_t w, uint32_t h) {
    WGPUSurfaceConfiguration config = {0};
    config.device = gpu.device;
    config.format = gpu.surface_format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = w;
    config.height = h;
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    config.presentMode = WGPUPresentMode_Fifo;
    wgpuSurfaceConfigure(gpu.surface, &config);
    gpu.surface_width = w;
    gpu.surface_height = h;
}

int32_t skull_wgpu_present(uint64_t window, const uint8_t *shader, size_t shader_len, const float *instances,
                           size_t instance_floats, const uint32_t *batches, size_t batch_words,
                           const uint32_t *lamp_batches, size_t lamp_words, const float *uniforms, size_t uniform_len, const float *overlay,
                           size_t overlay_floats, const float *joints, size_t joint_floats,
                           const float *specks, size_t speck_floats, const float *faces, size_t face_floats,
                           const uint32_t *bounce, size_t bounce_words, const float *moved, size_t moved_floats,
                        const uint32_t *moved_batches, size_t moved_words, uint32_t w, uint32_t h) {
    Job job = {shader, shader_len, instances, instance_floats, batches, batch_words, lamp_batches, lamp_words,
               uniforms, uniform_len, overlay, overlay_floats, joints, joint_floats, specks, speck_floats, faces, face_floats,
               bounce, bounce_words, moved, moved_floats, moved_batches, moved_words, w, h};
    int code = prepare(&job);
    if (code) return code;
    if (!attach_window(window)) return 8;
    Output *out = gpu_output_for(gpu.surface_format);
    if (!out) return 3;
    if (gpu.surface_width != w || gpu.surface_height != h) configure(w, h);

    WGPUSurfaceTexture next = {0};
    wgpuSurfaceGetCurrentTexture(gpu.surface, &next);
    if (next.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        next.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        /* Resizing or minimizing can invalidate the surface for a frame. */
        if (next.texture) wgpuTextureRelease(next.texture);
        configure(w, h);
        return 0;
    }
    WGPUTextureView view = wgpuTextureCreateView(next.texture, NULL);
    WGPUCommandEncoder encoder = encode_picture(&job, 0);
    encode_output(encoder, &job, out, view);
    submit(encoder);
    wgpuSurfacePresent(gpu.surface);
    wgpuTextureViewRelease(view);
    wgpuTextureRelease(next.texture);
    return gpu.failed ? 7 : 0;
}
