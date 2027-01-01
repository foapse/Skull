#define COBJMACROS
#include <d3d11.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SHADOW_SIZE 2048
#define FLOATS_PER_VERTEX 9
#define RELEASE(x) do { if (x) { IUnknown_Release((IUnknown *)(x)); (x) = NULL; } } while (0)

static const char *SHADERS =
    "cbuffer Frame : register(b0) {\n"
    "    row_major float4x4 view_proj;\n"
    "    row_major float4x4 light_view_proj;\n"
    "    float4 eye;\n"
    "    float4 sun;\n"
    "    float4 sky;\n"
    "    float4 options;\n"
    "};\n"
    "Texture2D<float> shadow_map : register(t0);\n"
    "SamplerComparisonState shadow_sampler : register(s0);\n"
    "struct In { float3 pos : POSITION; float3 normal : NORMAL; float3 color : COLOR; };\n"
    "struct Out { float4 pos : SV_POSITION; float3 world : WORLD; float3 normal : NORMAL; float3 color : COLOR; };\n"
    "Out vs_main(In v) {\n"
    "    Out o;\n"
    "    o.pos = mul(float4(v.pos, 1), view_proj);\n"
    "    o.world = v.pos;\n"
    "    o.normal = v.normal;\n"
    "    o.color = v.color;\n"
    "    return o;\n"
    "}\n"
    "float4 vs_shadow(In v) : SV_POSITION { return mul(float4(v.pos, 1), light_view_proj); }\n"
    "float lit_fraction(float3 world, float3 n) {\n"
    "    float4 p = mul(float4(world + n * options.y, 1), light_view_proj);\n"
    "    float2 uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);\n"
    "    float sum = 0;\n"
    "    for (int y = -2; y <= 2; y++)\n"
    "        for (int x = -2; x <= 2; x++)\n"
    "            sum += shadow_map.SampleCmpLevelZero(shadow_sampler, uv + float2(x, y) / 2048.0, p.z - 0.0008);\n"
    "    return sum / 25.0;\n"
    "}\n"
    "float4 ps_main(Out i) : SV_TARGET {\n"
    "    if (options.x < 0.5) return float4(i.color, 1);\n"
    "    float3 n = normalize(i.normal);\n"
    "    float3 albedo = pow(i.color, 2.2);\n"
    "    float3 horizon = pow(sky.rgb, 2.2);\n"
    "    float3 ambient = lerp(float3(0.16, 0.13, 0.11), horizon * 0.75 + 0.08, n.y * 0.5 + 0.5);\n"
    "    float direct = saturate(dot(n, sun.xyz));\n"
    "    if (direct > 0) direct *= lit_fraction(i.world, n);\n"
    "    float3 view = normalize(eye.xyz - i.world);\n"
    "    float gloss = pow(saturate(dot(n, normalize(view + sun.xyz))), 48) * 0.12 * direct;\n"
    "    float3 c = albedo * (ambient + float3(1.05, 0.97, 0.86) * direct) + gloss;\n"
    "    float fog = saturate((distance(eye.xyz, i.world) - options.z) * options.w);\n"
    "    c = lerp(c, horizon, fog);\n"
    "    return float4(pow(saturate(c), 1.0 / 2.2), 1);\n"
    "}\n"
    "struct Back { float4 pos : SV_POSITION; float t : T; };\n"
    "Back vs_sky(uint id : SV_VertexID) {\n"
    "    Back o;\n"
    "    float2 uv = float2(id & 2, (id << 1) & 2);\n"
    "    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);\n"
    "    o.t = uv.y;\n"
    "    return o;\n"
    "}\n"
    "float4 ps_sky(Back i) : SV_TARGET {\n"
    "    float3 top = sky.rgb * float3(0.72, 0.8, 0.94);\n"
    "    float3 low = lerp(sky.rgb, float3(1, 1, 1), 0.3);\n"
    "    return float4(lerp(top, low, saturate(i.t * 1.25)), 1);\n"
    "}\n";

typedef struct {
    float view_proj[16];
    float light_view_proj[16];
    float eye[4];
    float sun[4];
    float sky[4];
    float options[4];
} Frame;

static struct {
    ID3D11Device *device;
    ID3D11DeviceContext *ctx;
    ID3D11VertexShader *vs, *vs_shadow, *vs_sky;
    ID3D11PixelShader *ps, *ps_sky;
    ID3D11InputLayout *layout;
    ID3D11Buffer *constants, *vertices;
    size_t vertex_capacity;
    ID3D11RasterizerState *raster, *raster_shadow;
    ID3D11DepthStencilState *depth_on, *depth_off;
    ID3D11SamplerState *compare;
    ID3D11DepthStencilView *shadow_dsv;
    ID3D11ShaderResourceView *shadow_srv;
    uint32_t width, height;
    ID3D11Texture2D *msaa, *msaa_depth, *resolved, *staging;
    ID3D11RenderTargetView *msaa_rtv;
    ID3D11DepthStencilView *msaa_dsv;
} g;

static ID3DBlob *compile(const char *entry, const char *target) {
    ID3DBlob *code = NULL, *errors = NULL;
    HRESULT hr = D3DCompile(SHADERS, strlen(SHADERS), NULL, NULL, NULL, entry, target,
                            D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    RELEASE(errors);
    return SUCCEEDED(hr) ? code : NULL;
}

static int create_shaders(void) {
    ID3DBlob *vs = compile("vs_main", "vs_5_0"), *shadow = compile("vs_shadow", "vs_5_0");
    ID3DBlob *sky = compile("vs_sky", "vs_5_0"), *ps = compile("ps_main", "ps_5_0");
    ID3DBlob *ps_sky = compile("ps_sky", "ps_5_0");
    if (!vs || !shadow || !sky || !ps || !ps_sky) return 0;

    D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    g.device->lpVtbl->CreateVertexShader(g.device, ID3D10Blob_GetBufferPointer(vs),
                                         ID3D10Blob_GetBufferSize(vs), NULL, &g.vs);
    g.device->lpVtbl->CreateVertexShader(g.device, ID3D10Blob_GetBufferPointer(shadow),
                                         ID3D10Blob_GetBufferSize(shadow), NULL, &g.vs_shadow);
    g.device->lpVtbl->CreateVertexShader(g.device, ID3D10Blob_GetBufferPointer(sky),
                                         ID3D10Blob_GetBufferSize(sky), NULL, &g.vs_sky);
    g.device->lpVtbl->CreatePixelShader(g.device, ID3D10Blob_GetBufferPointer(ps),
                                        ID3D10Blob_GetBufferSize(ps), NULL, &g.ps);
    g.device->lpVtbl->CreatePixelShader(g.device, ID3D10Blob_GetBufferPointer(ps_sky),
                                        ID3D10Blob_GetBufferSize(ps_sky), NULL, &g.ps_sky);
    g.device->lpVtbl->CreateInputLayout(g.device, elements, 3, ID3D10Blob_GetBufferPointer(vs),
                                        ID3D10Blob_GetBufferSize(vs), &g.layout);
    RELEASE(vs); RELEASE(shadow); RELEASE(sky); RELEASE(ps); RELEASE(ps_sky);
    return g.vs && g.vs_shadow && g.vs_sky && g.ps && g.ps_sky && g.layout;
}

static int create_device(void) {
    if (g.device) return 1;
    D3D_DRIVER_TYPE drivers[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    for (int i = 0; i < 2 && !g.device; i++) {
        D3D11CreateDevice(NULL, drivers[i], NULL, 0, &level, 1, D3D11_SDK_VERSION,
                          &g.device, NULL, &g.ctx);
    }
    if (!g.device || !create_shaders()) return 0;

    D3D11_BUFFER_DESC cb = {sizeof(Frame), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    ID3D11Device_CreateBuffer(g.device, &cb, NULL, &g.constants);

    D3D11_RASTERIZER_DESC raster = {D3D11_FILL_SOLID, D3D11_CULL_BACK};
    raster.FrontCounterClockwise = TRUE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    ID3D11Device_CreateRasterizerState(g.device, &raster, &g.raster);
    raster.CullMode = D3D11_CULL_NONE;
    raster.MultisampleEnable = FALSE;
    raster.SlopeScaledDepthBias = 2.0f;
    ID3D11Device_CreateRasterizerState(g.device, &raster, &g.raster_shadow);

    D3D11_DEPTH_STENCIL_DESC depth = {TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS_EQUAL};
    ID3D11Device_CreateDepthStencilState(g.device, &depth, &g.depth_on);
    depth.DepthEnable = FALSE;
    ID3D11Device_CreateDepthStencilState(g.device, &depth, &g.depth_off);

    D3D11_SAMPLER_DESC sampler = {D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT,
                                  D3D11_TEXTURE_ADDRESS_BORDER, D3D11_TEXTURE_ADDRESS_BORDER,
                                  D3D11_TEXTURE_ADDRESS_BORDER};
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    for (int i = 0; i < 4; i++) sampler.BorderColor[i] = 1.0f;
    ID3D11Device_CreateSamplerState(g.device, &sampler, &g.compare);

    D3D11_TEXTURE2D_DESC map = {SHADOW_SIZE, SHADOW_SIZE, 1, 1, DXGI_FORMAT_R32_TYPELESS, {1, 0},
                                D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE};
    ID3D11Texture2D *shadow = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(g.device, &map, NULL, &shadow))) return 0;
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv = {DXGI_FORMAT_D32_FLOAT, D3D11_DSV_DIMENSION_TEXTURE2D};
    ID3D11Device_CreateDepthStencilView(g.device, (ID3D11Resource *)shadow, &dsv, &g.shadow_dsv);
    D3D11_SHADER_RESOURCE_VIEW_DESC srv = {DXGI_FORMAT_R32_FLOAT, D3D11_SRV_DIMENSION_TEXTURE2D};
    srv.Texture2D.MipLevels = 1;
    ID3D11Device_CreateShaderResourceView(g.device, (ID3D11Resource *)shadow, &srv, &g.shadow_srv);
    RELEASE(shadow);
    return g.shadow_dsv && g.shadow_srv;
}

static int create_targets(uint32_t w, uint32_t h) {
    if (g.width == w && g.height == h) return 1;
    RELEASE(g.msaa_rtv); RELEASE(g.msaa_dsv);
    RELEASE(g.msaa); RELEASE(g.msaa_depth); RELEASE(g.resolved); RELEASE(g.staging);
    g.width = g.height = 0;

    D3D11_TEXTURE2D_DESC color = {w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {4, 0},
                                  D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    if (FAILED(ID3D11Device_CreateTexture2D(g.device, &color, NULL, &g.msaa))) return 0;
    D3D11_TEXTURE2D_DESC depth = color;
    depth.Format = DXGI_FORMAT_D32_FLOAT;
    depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(ID3D11Device_CreateTexture2D(g.device, &depth, NULL, &g.msaa_depth))) return 0;

    color.SampleDesc.Count = 1;
    color.BindFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(g.device, &color, NULL, &g.resolved))) return 0;
    color.Usage = D3D11_USAGE_STAGING;
    color.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(ID3D11Device_CreateTexture2D(g.device, &color, NULL, &g.staging))) return 0;

    ID3D11Device_CreateRenderTargetView(g.device, (ID3D11Resource *)g.msaa, NULL, &g.msaa_rtv);
    ID3D11Device_CreateDepthStencilView(g.device, (ID3D11Resource *)g.msaa_depth, NULL, &g.msaa_dsv);
    if (!g.msaa_rtv || !g.msaa_dsv) return 0;
    g.width = w;
    g.height = h;
    return 1;
}

static int upload(const float *data, size_t floats) {
    size_t bytes = floats * sizeof(float);
    if (bytes > g.vertex_capacity) {
        RELEASE(g.vertices);
        g.vertex_capacity = 0;
        size_t capacity = bytes + bytes / 2;
        D3D11_BUFFER_DESC desc = {(UINT)capacity, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER,
                                  D3D11_CPU_ACCESS_WRITE};
        if (FAILED(ID3D11Device_CreateBuffer(g.device, &desc, NULL, &g.vertices))) return 0;
        g.vertex_capacity = capacity;
    }
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(ID3D11DeviceContext_Map(g.ctx, (ID3D11Resource *)g.vertices, 0,
                                       D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return 0;
    memcpy(mapped.pData, data, bytes);
    ID3D11DeviceContext_Unmap(g.ctx, (ID3D11Resource *)g.vertices, 0);
    return 1;
}

static void normalize(float v[3]) {
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 0) { v[0] /= len; v[1] /= len; v[2] /= len; }
}

static void cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] +
                             a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
}

static void look_at(const float eye[3], const float target[3], float out[16]) {
    float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
    float up[3] = {0, 1, 0}, r[3], u[3];
    normalize(f);
    cross(f, up, r);
    if (dot(r, r) < 1e-8f) { r[0] = 1; r[1] = 0; r[2] = 0; }
    normalize(r);
    cross(r, f, u);
    float m[16] = {r[0], u[0], f[0], 0, r[1], u[1], f[1], 0, r[2], u[2], f[2], 0,
                   -dot(r, eye), -dot(u, eye), -dot(f, eye), 1};
    memcpy(out, m, sizeof(m));
}

static void orthographic(float w, float h, float near_z, float far_z, float out[16]) {
    float m[16] = {2 / w, 0, 0, 0, 0, 2 / h, 0, 0, 0, 0, 1 / (far_z - near_z), 0,
                   0, 0, -near_z / (far_z - near_z), 1};
    memcpy(out, m, sizeof(m));
}

static void perspective(float fov, float aspect, float near_z, float far_z, float out[16]) {
    float y = 1.0f / tanf(fov * 0.5f);
    float a = far_z / (far_z - near_z);
    float m[16] = {y / aspect, 0, 0, 0, 0, y, 0, 0, 0, 0, a, 1, 0, 0, -near_z * a, 0};
    memcpy(out, m, sizeof(m));
}

/* view: eye, target, fov, ortho height, is3d, sky rgb, scene center, scene radius */
static void fill_frame(const float *view, float aspect, Frame *frame) {
    const float *eye = view, *target = view + 3, *center = view + 12;
    int solid = view[8] > 0.5f;
    float radius = view[15] > 1 ? view[15] : 1;
    float camera[16], projection[16];

    look_at(eye, target, camera);
    if (solid) perspective(view[6] * 0.01745329f, aspect, 0.1f, 2000.0f, projection);
    else orthographic(view[7] * aspect, view[7], 0.1f, 1000.0f, projection);
    multiply(camera, projection, frame->view_proj);

    float sun[3] = {-0.55f, 0.72f, 0.42f};
    normalize(sun);
    float light_eye[3] = {center[0] + sun[0] * radius * 2, center[1] + sun[1] * radius * 2,
                          center[2] + sun[2] * radius * 2};
    look_at(light_eye, center, camera);
    orthographic(radius * 2, radius * 2, 0.1f, radius * 4, projection);
    multiply(camera, projection, frame->light_view_proj);

    float distance[3] = {eye[0] - center[0], eye[1] - center[1], eye[2] - center[2]};
    memcpy(frame->eye, eye, 3 * sizeof(float));
    memcpy(frame->sun, sun, 3 * sizeof(float));
    memcpy(frame->sky, view + 9, 3 * sizeof(float));
    frame->options[0] = solid ? 1.0f : 0.0f;
    frame->options[1] = radius / SHADOW_SIZE * 3.5f;
    frame->options[2] = sqrtf(dot(distance, distance)) + radius;
    frame->options[3] = 1.0f / (radius * 4);
}

int32_t skull_gpu_render(const float *verts, size_t floats, const float *view, size_t view_len,
                         uint32_t w, uint32_t h, uint8_t *out, size_t out_len) {
    if (view_len < 16 || !w || !h || w > 8192 || h > 8192 || out_len < (size_t)w * h * 4) return 1;
    if (!create_device()) return 2;
    if (!create_targets(w, h)) return 3;
    if (floats && !upload(verts, floats)) return 4;

    Frame frame = {0};
    fill_frame(view, (float)w / (float)h, &frame);
    ID3D11DeviceContext_UpdateSubresource(g.ctx, (ID3D11Resource *)g.constants, 0, NULL, &frame, 0, 0);

    int solid = view[8] > 0.5f;
    UINT count = (UINT)(floats / FLOATS_PER_VERTEX);
    UINT stride = FLOATS_PER_VERTEX * sizeof(float), offset = 0;
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(g.ctx, 0, 1, &none);
    ID3D11DeviceContext_VSSetConstantBuffers(g.ctx, 0, 1, &g.constants);
    ID3D11DeviceContext_PSSetConstantBuffers(g.ctx, 0, 1, &g.constants);
    ID3D11DeviceContext_PSSetSamplers(g.ctx, 0, 1, &g.compare);
    ID3D11DeviceContext_IASetPrimitiveTopology(g.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_IASetInputLayout(g.ctx, g.layout);
    if (count) ID3D11DeviceContext_IASetVertexBuffers(g.ctx, 0, 1, &g.vertices, &stride, &offset);

    ID3D11DeviceContext_ClearDepthStencilView(g.ctx, g.shadow_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    if (solid && count) {
        D3D11_VIEWPORT area = {0, 0, SHADOW_SIZE, SHADOW_SIZE, 0, 1};
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &area);
        ID3D11DeviceContext_RSSetState(g.ctx, g.raster_shadow);
        ID3D11DeviceContext_OMSetDepthStencilState(g.ctx, g.depth_on, 0);
        ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 0, NULL, g.shadow_dsv);
        ID3D11DeviceContext_VSSetShader(g.ctx, g.vs_shadow, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, NULL, NULL, 0);
        ID3D11DeviceContext_Draw(g.ctx, count, 0);
    }

    D3D11_VIEWPORT area = {0, 0, (float)w, (float)h, 0, 1};
    float flat[4] = {view[9], view[10], view[11], 1};
    ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 1, &g.msaa_rtv, g.msaa_dsv);
    ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &area);
    ID3D11DeviceContext_RSSetState(g.ctx, g.raster);
    ID3D11DeviceContext_ClearRenderTargetView(g.ctx, g.msaa_rtv, flat);
    ID3D11DeviceContext_ClearDepthStencilView(g.ctx, g.msaa_dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);

    if (solid) {
        ID3D11DeviceContext_OMSetDepthStencilState(g.ctx, g.depth_off, 0);
        ID3D11DeviceContext_VSSetShader(g.ctx, g.vs_sky, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, g.ps_sky, NULL, 0);
        ID3D11DeviceContext_Draw(g.ctx, 3, 0);
    }
    if (count) {
        ID3D11DeviceContext_OMSetDepthStencilState(g.ctx, g.depth_on, 0);
        ID3D11DeviceContext_VSSetShader(g.ctx, g.vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, g.ps, NULL, 0);
        ID3D11DeviceContext_PSSetShaderResources(g.ctx, 0, 1, &g.shadow_srv);
        ID3D11DeviceContext_Draw(g.ctx, count, 0);
    }

    ID3D11DeviceContext_ResolveSubresource(g.ctx, (ID3D11Resource *)g.resolved, 0,
                                           (ID3D11Resource *)g.msaa, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    ID3D11DeviceContext_CopyResource(g.ctx, (ID3D11Resource *)g.staging, (ID3D11Resource *)g.resolved);

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(ID3D11DeviceContext_Map(g.ctx, (ID3D11Resource *)g.staging, 0,
                                       D3D11_MAP_READ, 0, &mapped))) return 5;
    for (uint32_t y = 0; y < h; y++)
        memcpy(out + (size_t)y * w * 4, (const uint8_t *)mapped.pData + (size_t)y * mapped.RowPitch,
               (size_t)w * 4);
    ID3D11DeviceContext_Unmap(g.ctx, (ID3D11Resource *)g.staging, 0);
    return 0;
}
