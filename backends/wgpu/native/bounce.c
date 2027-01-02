#include "gpu.h"

#define POINTS (BOUNCE_X * BOUNCE_Y * BOUNCE_Z)
#define VOXELS (POINTS * BOUNCE_CELLS * BOUNCE_CELLS * BOUNCE_CELLS)
/* The side of the largest of the three views into the voxels. */
#define WIDEST ((BOUNCE_X > BOUNCE_Z ? BOUNCE_X : BOUNCE_Z) * BOUNCE_CELLS)
/* Rounds for a box that has nothing measured yet, so that light has bounced more than once. */
#define FIRST_ROUNDS 5

static uint64_t measured_bytes(void) { return (uint64_t)POINTS * BOUNCE_TEXELS * 16; }

int gpu_bounce_setup(void) {
    WGPUBufferUsage storage = WGPUBufferUsage_Storage;
    gpu.voxels = gpu_new_buffer((uint64_t)VOXELS * 8, storage | WGPUBufferUsage_CopyDst);
    /* One word for every four voxels each way that holds anything, so that rays skip the rest. */
    gpu.bricks = gpu_new_buffer((uint64_t)VOXELS / 64 * 4, storage | WGPUBufferUsage_CopyDst);
    gpu.rays = gpu_new_buffer((uint64_t)POINTS * BOUNCE_RAYS * 16, storage);
    gpu.measured = gpu_new_buffer(measured_bytes(), storage | WGPUBufferUsage_CopySrc);
    gpu.probes = gpu_new_buffer(measured_bytes(), storage | WGPUBufferUsage_CopyDst);
    /* Several samples a pixel, so that thin things are caught more often. */
    if (!gpu_new_target(&gpu.voxel_dummy, WIDEST, WIDEST, WGPUTextureFormat_R8Unorm, SAMPLES,
                        WGPUTextureUsage_RenderAttachment)) return 0;
    return gpu.voxels && gpu.bricks && gpu.rays && gpu.measured && gpu.probes && !gpu.failed;
}

/* Every surface in the box leaves its color and which ways it faces in the voxels, seen from
   three sides so that none is seen edge on only. */
static void fill_voxels(WGPUCommandEncoder encoder, const Job *job) {
    static const uint32_t across[3] = {BOUNCE_Z, BOUNCE_X, BOUNCE_X};
    static const uint32_t down[3] = {BOUNCE_Y, BOUNCE_Z, BOUNCE_Y};
    wgpuCommandEncoderClearBuffer(encoder, gpu.voxels, 0, WGPU_WHOLE_SIZE);
    wgpuCommandEncoderClearBuffer(encoder, gpu.bricks, 0, WGPU_WHOLE_SIZE);
    for (uint32_t axis = 0; axis < 3; axis++) {
        float view[16] = {0};
        view[0] = (float)axis;
        wgpuQueueWriteBuffer(gpu.queue, gpu.face_buffer, (VOXEL_SLOT + axis) * FACE_STRIDE, view, sizeof(view));
        WGPURenderPassColorAttachment color = {0};
        color.view = gpu.voxel_dummy.view;
        color.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        color.loadOp = WGPULoadOp_Clear;
        color.storeOp = WGPUStoreOp_Discard;
        WGPURenderPassDescriptor descriptor = {0};
        descriptor.colorAttachmentCount = 1;
        descriptor.colorAttachments = &color;
        WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &descriptor);
        wgpuRenderPassEncoderSetViewport(pass, 0, 0, (float)(across[axis] * BOUNCE_CELLS),
                                         (float)(down[axis] * BOUNCE_CELLS), 0, 1);
        uint32_t offset = (VOXEL_SLOT + axis) * FACE_STRIDE;
        wgpuRenderPassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
        wgpuRenderPassEncoderSetBindGroup(pass, 2, gpu.face_group, 1, &offset);
        wgpuRenderPassEncoderSetBindGroup(pass, 3, gpu.write_group, 0, NULL);
        if (job->bounce_words) {
            wgpuRenderPassEncoderSetVertexBuffer(pass, 1, gpu.instances.buffer, 0, WGPU_WHOLE_SIZE);
            for (size_t i = 0; i + BATCH_WORDS <= job->bounce_words; i += BATCH_WORDS)
                if (!gpu.meshes[job->bounce_batches[i]].skinned)
                    gpu_draw_batch(pass, job->bounce_batches + i, gpu.voxelize, gpu.voxelize);
        }
        wgpuRenderPassEncoderEnd(pass);
        wgpuRenderPassEncoderRelease(pass);
    }
}

/* Rays from every point through the voxels, then what they found sorted by direction. */
static void measure(WGPUCommandEncoder encoder) {
    WGPUComputePassEncoder pass = wgpuCommandEncoderBeginComputePass(encoder, NULL);
    wgpuComputePassEncoderSetBindGroup(pass, 0, gpu.frame_group, 0, NULL);
    wgpuComputePassEncoderSetBindGroup(pass, 1, gpu.trace_group, 0, NULL);
    wgpuComputePassEncoderSetPipeline(pass, gpu.trace);
    wgpuComputePassEncoderDispatchWorkgroups(pass, (BOUNCE_RAYS + 63) / 64, POINTS, 1);
    wgpuComputePassEncoderSetPipeline(pass, gpu.blend);
    wgpuComputePassEncoderDispatchWorkgroups(pass, (BOUNCE_TEXELS + 63) / 64, POINTS, 1);
    wgpuComputePassEncoderEnd(pass);
    wgpuComputePassEncoderRelease(pass);
    wgpuCommandEncoderCopyBufferToBuffer(encoder, gpu.measured, 0, gpu.probes, 0, measured_bytes());
}

void gpu_encode_bounce(WGPUCommandEncoder encoder, const Job *job) {
    const float *u = job->uniforms;
    if (u[44] <= 0.5f || u[BOUNCE_STRENGTH] <= 0.0f) return;
    int moved = !gpu.bounced;
    for (int i = 0; i < 3; i++) {
        /* A step or two leaves most of what was measured where it belongs. */
        float by = u[BOUNCE_LOW + i] - gpu.bounce_low[i];
        if (by > 4.0f || by < -4.0f) moved = 1;
        gpu.bounce_low[i] = u[BOUNCE_LOW + i];
    }
    fill_voxels(encoder, job);
    for (int round = 0; round < (moved ? FIRST_ROUNDS : 1); round++) measure(encoder);
    gpu.bounced = 1;
}
