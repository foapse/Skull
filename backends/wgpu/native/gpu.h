#ifndef SKULL_GPU_H
#define SKULL_GPU_H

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
/* Six faces for each of the 32 lamps that can throw shadows, and the spacing of their matrices in
   the buffer. */
#define LAMP_FACES 192
#define FACE_STRIDE 256
/* The slot after the lamps' faces holds the wider view of the sun. */
#define FAR_SLOT LAMP_FACES
#define VERTEX_FLOATS 12
#define INSTANCE_FLOATS 28
#define MAX_MESHES 4096
#define MAX_TEXTURES 4096
/* A batch whose mesh carries this is blended over what is behind it and casts no shadow. */
#define GLASS_FLAG 0x10000u
#define MESH_OF(id) ((id) & (GLASS_FLAG - 1))

/* The mesh that is drawn as water, after everything solid and casting no shadow. */
#define WATER_MESH 9
#define BATCH_WORDS 4
/* A lamp, then a batch. */
#define LAMP_WORDS 5
#define OVERLAY_FLOATS 6
#define SPECK_FLOATS 16
/* As the mesh of a batch: particles, not a mesh. */
#define SPECK_FLAG 0x20000u
#define RIGGED_FLOATS 20
#define FIRST_JOINTS 256
#define UNIFORM_FLOATS 1000
/* How many boxes of mist a frame has. */
#define MISTS 896
/* The distance that is sharp, 0 for no blur. */
#define FOCUS 996
/* How much motion is smeared, and how many steps lie between this picture and the last. */
#define MOTION 998
#define STEPS 999
#define SECONDS 35
#define EYE 32
#define LIT 44
/* Filled here: where to look within a pixel, then the way back to the frame before. */
#define JITTER 876
#define SCENE_WIDTH 48
#define SCENE_HEIGHT 49
#define SCENE_LEFT 592
#define SCENE_TOP 593
/* The exposure a level asks for, 0 to adapt, and where the adapted one goes. */
#define EXPOSURE 600
#define ADAPTED 611
/* Where the wider sun view and whether there is one sit in the uniforms. */
#define FAR_MATRIX 572
#define FAR_FLAG 588
/* How much bounced light counts, and the box it bounces in. */
#define BOUNCE_LOW 868
#define BOUNCE_STRENGTH 872
/* As in engine/render: points across, up and deep. Each way a point spans six voxels. */
#define BOUNCE_X 24
#define BOUNCE_Y 12
#define BOUNCE_Z 24
#define BOUNCE_CELLS 6
#define BOUNCE_TEXELS 180
#define BOUNCE_RAYS 192
/* The three views that fill the voxels, after the sun's in the buffer of view matrices. */
#define VOXEL_SLOT (FAR_SLOT + 1)
#define VIEW_SLOTS (VOXEL_SLOT + 3)
#define SAMPLES 4
#define SCENE_FORMAT WGPUTextureFormat_RGBA16Float
#define PICTURE_FORMAT WGPUTextureFormat_RGBA8Unorm
#define BLOOM_LEVELS 5
#define OCCLUSION_FORMAT WGPUTextureFormat_RGBA8Unorm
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
    int skinned;
} Mesh;

typedef struct {
    Target target, bumps, shine, glow;
    WGPUBindGroup group;
} Image;

/* The last pass writes to a window or to a readback texture, which may differ in format. */
typedef struct {
    WGPUTextureFormat format;
    WGPURenderPipeline present, overlay;
} Output;

typedef struct {
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue queue;
    WGPUShaderModule module;
    WGPUBindGroupLayout layouts[13];
    WGPUPipelineLayout frame_only, casting, lamp_casting, lit, textured, occluding, watery, filling, tracing;
    WGPURenderPipeline voxelize;
    WGPUComputePipeline trace, blend;
    /* The voxels of what stands around, and the light measured at the points among them. */
    WGPUBuffer voxels, bricks, rays, probes, measured;
    WGPUBindGroup write_group, trace_group;
    Target voxel_dummy;
    float bounce_low[3];
    int bounced;
    /* The finished picture of this frame, what has been gathered from frames, and the camera it
       was gathered with. */
    WGPURenderPipeline compose, temporal;
    WGPUPipelineLayout gathering;
    Target composed, history[2];
    WGPUBindGroup temporal_groups[2], copy_groups[2];
    float camera[16], eye[3];
    /* The exposure the picture has adapted to, kept from frame to frame. */
    /* Mist is gathered at half size and then laid over the scene. */
    WGPURenderPipeline mist, mist_over;
    Target mist_target;
    WGPUBindGroup mist_group;
    /* What is out of focus is blurred at half size: the scene made small, then what lies around
       and behind the sharp distance, then what stands before it. */
    WGPURenderPipeline focus_shrink, focus_far, focus_near, focus_over, focus_front;
    Target focus_small, focus_soft, focus_close;
    /* The depth with each of these, in that order, and with the scene. */
    WGPUBindGroup focus_groups[4];
    /* How far each moving thing came, the most of each tile, and what smears the scene. */
    WGPURenderPipeline moved, moved_skinned, motion_tile, motion;
    Target velocity, widest;
    WGPUBindGroup tile_group, motion_group;
    /* The time of the level in the picture before. */
    float picture_time;
    WGPUComputePipeline metering;
    WGPUBuffer meter;
    WGPUBindGroup meter_group;
    uint32_t spot;
    int latest, gathered;
    WGPURenderPipeline solid, shadow, solid_skinned, shadow_skinned, lamp, lamp_skinned, far_sun, far_sun_skinned, sky, bright, down, up, occlude, speck, water, mirror, glass, glass_skinned;
    WGPUSampler smooth_sampler, wrap_sampler, block_sampler, shadow_sampler;
    Image images[MAX_TEXTURES];
    /* A normal map that tilts nothing. */
    Target flat, panorama;
    WGPUSampler panorama_sampler;
    Output outputs[2];
    WGPUBuffer uniforms, joints;
    size_t joint_capacity;
    WGPUBuffer morphs;
    uint64_t morph_bytes;
    Mesh meshes[MAX_MESHES];
    Stream instances, overlay, specks, movers;
    WGPUBindGroup frame_group, shadow_group, occlude_group, present_group, down_groups[BLOOM_LEVELS], up_groups[BLOOM_LEVELS];
    Target shadow_map, color, depth, resolved, picture, occlusion, bloom[BLOOM_LEVELS];
    /* The scene as it was before the water, which the water looks through to. */
    Target behind;
    WGPUBindGroup behind_group;
    Target lamp_maps, far_map;
    /* How many lamps there is room for in `lamp_maps`. */
    uint32_t lamp_room;
    WGPUTextureView lamp_faces[LAMP_FACES];
    WGPUBuffer face_buffer;
    WGPUBindGroup face_group;
    WGPUBuffer readback;
    uint32_t picture_width, picture_height;
    uint32_t width, height, row_bytes;
    WGPUSurface surface;
    uint64_t window;
    WGPUTextureFormat surface_format;
    uint32_t surface_width, surface_height;
    int ready, failed;
} Gpu;

extern Gpu gpu;

typedef struct {
    const uint8_t *shader;
    size_t shader_len;
    const float *instances;
    size_t instance_floats;
    const uint32_t *batches;
    size_t batch_words;
    const uint32_t *lamp_batches;
    size_t lamp_words;
    const float *uniforms;
    size_t uniform_len;
    const float *overlay;
    size_t overlay_floats;
    const float *joints;
    size_t joint_floats;
    const float *specks;
    size_t speck_floats;
    const float *faces;
    size_t face_floats;
    const uint32_t *bounce_batches;
    size_t bounce_words;
    const float *moved;
    size_t moved_floats;
    const uint32_t *moved_batches;
    size_t moved_words;
    uint32_t width, height;
} Job;

WGPUStringView gpu_text(const char *s);
void gpu_on_map(WGPUMapAsyncStatus status, WGPUStringView message, void *userdata1, void *userdata2);
int gpu_request_device(void);
WGPUBuffer gpu_new_buffer(uint64_t size, WGPUBufferUsage usage);
int gpu_new_target(Target *target, uint32_t w, uint32_t h, WGPUTextureFormat format,
                      uint32_t samples, WGPUTextureUsage usage);
void gpu_drop_target(Target *target);
WGPUBindGroup gpu_new_group(WGPUBindGroupLayout layout, const WGPUBindGroupEntry *entries, size_t count);
/* Makes room for `floats` joint floats, and rebinds the frame group to the new buffer. */
int gpu_fit_joints(size_t floats);
int gpu_set_morphs(const float *data, size_t floats);
int gpu_setup(const uint8_t *shader, size_t shader_len);
/* Makes room for the shadow maps of `lamps` lamps, and binds them. */
int gpu_fit_lamps(uint32_t lamps);
Output *gpu_output_for(WGPUTextureFormat format);
int gpu_resize(uint32_t w, uint32_t h);
void gpu_draw_batch(WGPURenderPassEncoder pass, const uint32_t *batch, WGPURenderPipeline plain,
                    WGPURenderPipeline skinned);
int gpu_bounce_setup(void);
void gpu_encode_bounce(WGPUCommandEncoder encoder, const Job *job);
void gpu_post_pass(WGPUCommandEncoder encoder, WGPURenderPipeline pipeline, WGPUBindGroup group,
                   WGPUTextureView target, WGPULoadOp load);
int gpu_temporal_samples(const Job *job, int offline);
void gpu_temporal_step(const Job *job, int n, int count);
void gpu_encode_temporal(WGPUCommandEncoder encoder);
int gpu_upload(Target *target, uint32_t w, uint32_t h, const uint8_t *pixels);
int gpu_store_image(uint32_t id, uint32_t w, uint32_t h, const uint8_t *pixels);
int gpu_set_panorama(uint32_t w, uint32_t h, const uint8_t *pixels);
int gpu_store_detail(uint32_t id, uint32_t kind, uint32_t w, uint32_t h, const uint8_t *pixels);

#endif
