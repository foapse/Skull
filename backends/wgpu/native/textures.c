#include "gpu.h"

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
    wgpuQueueWriteTexture(gpu.queue, &to, data, (size_t)w * h * 4, &layout, &size);
}

int gpu_upload(Target *target, uint32_t w, uint32_t h, const uint8_t *pixels) {
    gpu_drop_target(target);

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
    target->texture = wgpuDeviceCreateTexture(gpu.device, &descriptor);
    if (!target->texture) return 0;
    target->view = wgpuTextureCreateView(target->texture, NULL);
    if (!target->view) return 0;

    write_level(target->texture, 0, pixels, w, h);
    uint8_t *owned = NULL;
    for (uint32_t level = 1; level < levels; level++) {
        uint32_t half_w = w > 1 ? w / 2 : 1, half_h = h > 1 ? h / 2 : 1;
        uint8_t *smaller = malloc((size_t)half_w * half_h * 4);
        if (!smaller) { free(owned); return 0; }
        halve(owned ? owned : pixels, w, h, smaller, half_w, half_h);
        write_level(target->texture, level, smaller, half_w, half_h);
        free(owned);
        owned = smaller;
        w = half_w;
        h = half_h;
    }
    free(owned);
    return 1;
}

/* What an image does not bring is flat, or leaves the material as it is. */
static int regroup(Image *image) {
    RELEASE(BindGroup, image->group);
    WGPUBindGroupEntry entries[6] = {0};
    for (int i = 0; i < 6; i++) entries[i].binding = (uint32_t)i;
    entries[0].textureView = image->target.view;
    entries[1].sampler = gpu.wrap_sampler;
    entries[2].sampler = gpu.block_sampler;
    entries[3].textureView = image->bumps.view ? image->bumps.view : gpu.flat.view;
    entries[4].textureView = image->shine.view ? image->shine.view : gpu.images[0].target.view;
    entries[5].textureView = image->glow.view ? image->glow.view : gpu.flat.view;
    image->group = gpu_new_group(gpu.layouts[3], entries, 6);
    return image->group != NULL;
}

int gpu_store_image(uint32_t id, uint32_t w, uint32_t h, const uint8_t *pixels) {
    Image *image = &gpu.images[id];
    RELEASE(BindGroup, image->group);
    gpu_drop_target(&image->bumps);
    gpu_drop_target(&image->shine);
    gpu_drop_target(&image->glow);
    return gpu_upload(&image->target, w, h, pixels) && regroup(image);
}

int gpu_store_detail(uint32_t id, uint32_t kind, uint32_t w, uint32_t h, const uint8_t *pixels) {
    Image *image = &gpu.images[id];
    if (!image->target.view) return 0;
    Target *map = kind == 1 ? &image->bumps : kind == 2 ? &image->shine : &image->glow;
    return gpu_upload(map, w, h, pixels) && regroup(image);
}
