#include "gpu.h"

/* Spots within a pixel that are looked through one after another. */
#define SPOTS 8
/* How much of a new frame goes into what has been gathered. */
#define SHARE 0.07f

static float halton(uint32_t i, uint32_t base) {
    float part = 1.0f, sum = 0.0f;
    for (; i; i /= base) {
        part /= (float)base;
        sum += part * (float)(i % base);
    }
    return sum;
}

/* Matrices here are column by column, as the shaders read them. */
static void multiply(const double *a, const double *b, float *out) {
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            double sum = 0.0;
            for (int k = 0; k < 4; k++) sum += a[k * 4 + r] * b[c * 4 + k];
            out[c * 4 + r] = (float)sum;
        }
}

static int invert(const float *matrix, double *out) {
    double work[4][8] = {0};
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) work[r][c] = matrix[c * 4 + r];
        work[r][4 + r] = 1.0;
    }
    for (int c = 0; c < 4; c++) {
        int best = c;
        for (int r = c + 1; r < 4; r++)
            if (work[r][c] * work[r][c] > work[best][c] * work[best][c]) best = r;
        if (work[best][c] == 0.0) return 0;
        for (int k = 0; k < 8; k++) {
            double swap = work[c][k];
            work[c][k] = work[best][k];
            work[best][k] = swap;
        }
        double by = 1.0 / work[c][c];
        for (int k = 0; k < 8; k++) work[c][k] *= by;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            double factor = work[r][c];
            for (int k = 0; k < 8; k++) work[r][k] -= factor * work[c][k];
        }
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) out[c * 4 + r] = work[r][4 + c];
    return 1;
}

/* From where a point is on the screen now to where it was for `camera`. */
static int way_back(const float *camera, const float *now, float *out) {
    double inverse[16], then[16];
    if (!invert(now, inverse)) return 0;
    for (int i = 0; i < 16; i++) then[i] = camera[i];
    multiply(then, inverse, out);
    return 1;
}

/* Whether the camera is somewhere else altogether, so that what was gathered is of no use. */
static int cut(const Job *job) {
    if (!gpu.gathered) return 1;
    float before[16];
    if (!way_back(gpu.camera, job->uniforms, before)) return 1;
    /* Where the middle of the picture was: half a screen away is no turn of a single frame. */
    float w = before[11] * 0.99f + before[15];
    float x = (before[8] * 0.99f + before[12]) / w, y = (before[9] * 0.99f + before[13]) / w;
    if (!(x * x + y * y < 0.25f)) return 1;
    float gone = 0.0f;
    for (int i = 0; i < 3; i++) {
        float by = job->uniforms[EYE + i] - gpu.eye[i];
        gone += by * by;
    }
    return gone > 4.0f;
}

/* How many times the scene has to be drawn for this frame. A picture that is only read back and
   has nothing before it gathers all its spots at once. */
int gpu_temporal_samples(const Job *job, int offline) {
    return job->uniforms[LIT] > 0.5f && offline && cut(job) ? SPOTS : 1;
}

/* Says where in the pixel to look for sample `n` of `count`, and how it joins what is there. */
void gpu_temporal_step(const Job *job, int n, int count) {
    const float *u = job->uniforms;
    float next[20] = {0};
    for (int i = 0; i < 4; i++) next[4 + i * 5] = 1.0f;
    next[2] = 1.0f;
    if (u[LIT] > 0.5f) {
        uint32_t spot = count > 1 ? (uint32_t)n : gpu.spot++;
        next[0] = (halton(spot % SPOTS + 1, 2) - 0.5f) * 2.0f / u[SCENE_WIDTH];
        next[1] = (halton(spot % SPOTS + 1, 3) - 0.5f) * 2.0f / u[SCENE_HEIGHT];
        if (count > 1) {
            next[2] = 1.0f / (float)(n + 1);
            next[3] = 1.0f;
        } else if (!cut(job)) {
            next[2] = SHARE;
            way_back(gpu.camera, u, next + 4);
        }
    }
    /* Moving things say how far they came in one step; a picture may be more or less than that
       after the one before. One drawn from nothing shows a single step. */
    float steps = 1.0f;
    if (count == 1 && gpu.gathered) {
        steps = (u[SECONDS] - gpu.picture_time) * 60.0f;
        steps = steps < 0.0f ? 0.0f : steps > 3.0f ? 3.0f : steps;
    }
    wgpuQueueWriteBuffer(gpu.queue, gpu.uniforms, STEPS * sizeof(float), &steps, sizeof(steps));
    gpu.picture_time = u[SECONDS];
    wgpuQueueWriteBuffer(gpu.queue, gpu.uniforms, JITTER * sizeof(float), next, sizeof(next));
    memcpy(gpu.camera, u, sizeof(gpu.camera));
    memcpy(gpu.eye, u + EYE, sizeof(gpu.eye));
    gpu.gathered = u[LIT] > 0.5f;
    gpu.latest = !gpu.latest;
}

/* Puts the finished picture together and gathers it into `history[gpu.latest]`. */
void gpu_encode_temporal(WGPUCommandEncoder encoder) {
    gpu_post_pass(encoder, gpu.compose, gpu.present_group, gpu.composed.view, WGPULoadOp_Clear);
    gpu_post_pass(encoder, gpu.temporal, gpu.temporal_groups[gpu.latest], gpu.history[gpu.latest].view,
                  WGPULoadOp_Clear);
}
