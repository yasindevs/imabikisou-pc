#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_3.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "gfx.hpp"

using Microsoft::WRL::ComPtr;

namespace gfx {
namespace {

const char kSceneHlsl[] =
#include "scene.hlsl.inc"
    ;

struct {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11SamplerState> wrap, clamp;
    ComPtr<ID3D11ShaderResourceView> art, noise, logo;
    ComPtr<ID3D11Texture2D> capTex;
    ComPtr<ID3D11RenderTargetView> capRtv;
    int w = 0, h = 0;
} g;

void makeTarget() {
    ComPtr<ID3D11Texture2D> back;
    if (SUCCEEDED(g.swap->GetBuffer(0, IID_PPV_ARGS(&back)))) g.dev->CreateRenderTargetView(back.Get(), nullptr, &g.rtv);
}

ComPtr<ID3D11ShaderResourceView> makeTexture(int w, int h, DXGI_FORMAT format, const void* data, UINT pitch) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = (UINT)w;
    td.Height = (UINT)h;
    td.ArraySize = 1;
    td.Format = format;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(g.dev->CreateTexture2D(&td, nullptr, &tex))) return srv;
    g.ctx->UpdateSubresource(tex.Get(), 0, nullptr, data, pitch, 0);
    if (SUCCEEDED(g.dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) g.ctx->GenerateMips(srv.Get());
    return srv;
}

// ------------------------------------------------------------- noise ------

unsigned hash(unsigned x, unsigned y, unsigned seed) {
    unsigned h = x * 374761393u + y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// Tileable gradient noise with `cells` cells per side, x and y in 0..1.
float gradient(float x, float y, int cells, unsigned seed) {
    const float fx = x * (float)cells, fy = y * (float)cells;
    const int ix = (int)fx, iy = (int)fy;
    const float tx = fx - (float)ix, ty = fy - (float)iy;
    const auto dot = [&](int cx, int cy) {
        const float a = (float)(hash((unsigned)((ix + cx) % cells), (unsigned)((iy + cy) % cells), seed) & 1023u) * 0.00613592315f;
        return std::cos(a) * (tx - (float)cx) + std::sin(a) * (ty - (float)cy);
    };
    const float ux = tx * tx * tx * (tx * (tx * 6 - 15) + 10), uy = ty * ty * ty * (ty * (ty * 6 - 15) + 10);
    const float a = dot(0, 0) + (dot(1, 0) - dot(0, 0)) * ux, b = dot(0, 1) + (dot(1, 1) - dot(0, 1)) * ux;
    return a + (b - a) * uy;
}

void makeNoise() {
    constexpr int N = 512;
    std::vector<std::uint16_t> px((size_t)N * N * 4);
    const auto to16 = [](float v) { return (std::uint16_t)(std::clamp(v, 0.f, 1.f) * 65535.f + 0.5f); };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float u = ((float)x + 0.5f) / N, v = ((float)y + 0.5f) / N;
            float r = 0, gr = 0, b = 0, amp = 0.62f;
            for (int o = 0, cells = 4; o < 5; ++o, cells *= 2, amp *= 0.5f) {
                r += amp * gradient(u, v, cells, 11u + (unsigned)o);
                gr += amp * gradient(u, v, cells, 71u + (unsigned)o);
            }
            // Fibres: thin ridges along the level lines of a cloud.
            float ridge = 0;
            amp = 0.5f;
            for (int o = 0, cells = 16; o < 3; ++o, cells *= 2, amp *= 0.5f)
                ridge += amp * (1 - std::min(1.f, std::fabs(gradient(u, v, cells, 131u + (unsigned)o)) * 5));
            b = ridge;
            auto* p = &px[((size_t)y * N + (size_t)x) * 4];
            p[0] = to16(0.5f + r * 0.95f);
            p[1] = to16(0.5f + gr * 0.95f);
            p[2] = to16(b * 1.1f);
            p[3] = (std::uint16_t)(hash((unsigned)x, (unsigned)y, 977u) & 0xFFFF);
        }
    g.noise = makeTexture(N, N, DXGI_FORMAT_R16G16B16A16_UNORM, px.data(), N * 8);
}

bool makePipeline() {
    ComPtr<ID3DBlob> vs, ps, err;
    const UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    if (FAILED(D3DCompile(kSceneHlsl, sizeof kSceneHlsl - 1, "scene", nullptr, nullptr, "vs", "vs_4_0", flags, 0, &vs, &err)) ||
        FAILED(D3DCompile(kSceneHlsl, sizeof kSceneHlsl - 1, "scene", nullptr, nullptr, "ps", "ps_4_0", flags, 0, &ps, &err))) {
        if (err) OutputDebugStringA((const char*)err->GetBufferPointer());
        return false;
    }
    if (FAILED(g.dev->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &g.vs)) ||
        FAILED(g.dev->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &g.ps)))
        return false;
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Scene);
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(g.dev->CreateBuffer(&bd, nullptr, &g.cb))) return false;
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    g.dev->CreateSamplerState(&sd, &g.wrap);
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    g.dev->CreateSamplerState(&sd, &g.clamp);
    makeNoise();
    return g.noise != nullptr;
}

void drawScene(const Scene& s, ID3D11RenderTargetView* rtv, int w, int h) {
    auto* c = g.ctx.Get();
    c->UpdateSubresource(g.cb.Get(), 0, nullptr, &s, 0, 0);
    const D3D11_VIEWPORT vp{0, 0, (float)w, (float)h, 0, 1};
    c->OMSetRenderTargets(1, &rtv, nullptr);
    c->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    c->RSSetState(nullptr);
    c->RSSetViewports(1, &vp);
    c->IASetInputLayout(nullptr);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(g.vs.Get(), nullptr, 0);
    c->PSSetShader(g.ps.Get(), nullptr, 0);
    c->PSSetConstantBuffers(0, 1, g.cb.GetAddressOf());
    ID3D11ShaderResourceView* srv[] = {g.art.Get(), g.noise.Get(), g.logo.Get()};
    c->PSSetShaderResources(0, 3, srv);
    ID3D11SamplerState* smp[] = {g.wrap.Get(), g.clamp.Get()};
    c->PSSetSamplers(0, 2, smp);
    c->Draw(3, 0);
}

ComPtr<ID3D11ShaderResourceView> upload(const Image& i) {
    return i ? makeTexture(i.w, i.h, DXGI_FORMAT_R8G8B8A8_UNORM, i.rgba.data(), (UINT)i.w * 4) : nullptr;
}

} // namespace

// ------------------------------------------------------------- images -----

Image decode(const std::vector<std::uint8_t>& file) {
    Image out;
    if (file.empty()) return out;
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> st;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> conv;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) ||
        FAILED(f->CreateStream(&st)) || FAILED(st->InitializeFromMemory((BYTE*)file.data(), (DWORD)file.size())) ||
        FAILED(f->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &dec)) ||
        FAILED(dec->GetFrame(0, &frame)) || FAILED(f->CreateFormatConverter(&conv)) ||
        FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0,
                                WICBitmapPaletteTypeCustom)) ||
        FAILED(conv->GetSize(&w, &h)) || !w || !h || w > 8192 || h > 8192)
        return out;
    out.rgba.resize((size_t)w * h * 4);
    if (FAILED(conv->CopyPixels(nullptr, w * 4, (UINT)out.rgba.size(), out.rgba.data()))) return {};
    out.w = (int)w;
    out.h = (int)h;
    return out;
}

Image trim(const Image& in) {
    int x0 = in.w, y0 = in.h, x1 = -1, y1 = -1;
    for (int y = 0; y < in.h; ++y)
        for (int x = 0; x < in.w; ++x)
            if (in.rgba[((size_t)y * (size_t)in.w + (size_t)x) * 4 + 3] > 8) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    if (x1 < 0) return {};
    Image out;
    out.w = x1 - x0 + 1;
    out.h = y1 - y0 + 1;
    out.rgba.resize((size_t)out.w * (size_t)out.h * 4);
    for (int y = 0; y < out.h; ++y)
        std::memcpy(&out.rgba[(size_t)y * (size_t)out.w * 4], &in.rgba[((size_t)(y + y0) * (size_t)in.w + (size_t)x0) * 4],
                    (size_t)out.w * 4);
    return out;
}

// ------------------------------------------------------------- device -----

bool init(HWND__* hwnd) {
    RECT r{};
    GetClientRect(hwnd, &r);
    g.w = std::max(1L, r.right);
    g.h = std::max(1L, r.bottom);
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got;
    HRESULT hr = E_FAIL;
    for (const auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &g.swap, &g.dev, &got,
                                           &g.ctx);
        if (SUCCEEDED(hr)) break;
    }
    if (FAILED(hr)) return false;
    ComPtr<IDXGIFactory> factory;
    if (SUCCEEDED(g.swap->GetParent(IID_PPV_ARGS(&factory)))) factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    makeTarget();
    return makePipeline() && g.rtv;
}

void shutdown() {
    if (g.ctx) g.ctx->ClearState();
    g = {};
}

ID3D11Device* device() { return g.dev.Get(); }
ID3D11DeviceContext* context() { return g.ctx.Get(); }

void resize(int w, int h) {
    if (!g.swap || w <= 0 || h <= 0 || (w == g.w && h == g.h)) return;
    g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
    g.rtv.Reset();
    const HRESULT hr = g.swap->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, 0);
    makeTarget();
    // After a failure the next frame tries again, or present() reports the lost device.
    const bool ok = SUCCEEDED(hr) && g.rtv;
    g.w = ok ? w : 0;
    g.h = ok ? h : 0;
}

void setArt(const Image& i) { g.art = upload(i); }
void setLogo(const Image& i) { g.logo = upload(i); }

void beginFrame(const Scene& s) {
    if (g.rtv && g.w) drawScene(s, g.rtv.Get(), g.w, g.h);
}

bool present(bool vsync) {
    const HRESULT hr = g.swap->Present(vsync ? 1 : 0, 0);
    return hr != DXGI_ERROR_DEVICE_REMOVED && hr != DXGI_ERROR_DEVICE_RESET;
}

// ------------------------------------------------------------ capture -----

bool beginCapture(int w, int h) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = (UINT)w;
    td.Height = (UINT)h;
    td.MipLevels = td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    g.capRtv.Reset();
    g.capTex.Reset();
    return SUCCEEDED(g.dev->CreateTexture2D(&td, nullptr, &g.capTex)) &&
           SUCCEEDED(g.dev->CreateRenderTargetView(g.capTex.Get(), nullptr, &g.capRtv));
}

void drawCapture(const Scene& s) { drawScene(s, g.capRtv.Get(), (int)s.res[0], (int)s.res[1]); }

bool endCapture(const std::filesystem::path& png) {
    D3D11_TEXTURE2D_DESC td{};
    g.capTex->GetDesc(&td);
    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> st;
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(g.dev->CreateTexture2D(&td, nullptr, &st))) return false;
    g.ctx->CopyResource(st.Get(), g.capTex.Get());
    if (FAILED(g.ctx->Map(st.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    std::vector<std::uint8_t> rgb((size_t)td.Width * td.Height * 3);
    for (UINT y = 0; y < td.Height; ++y)
        for (UINT x = 0; x < td.Width; ++x)
            for (UINT k = 0; k < 3; ++k)  // WIC's PNG encoder takes BGR
                rgb[((size_t)y * td.Width + x) * 3 + k] = ((const std::uint8_t*)m.pData)[(size_t)y * m.RowPitch + x * 4 + 2 - k];
    g.ctx->Unmap(st.Get(), 0);
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> s;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
           SUCCEEDED(f->CreateStream(&s)) && SUCCEEDED(s->InitializeFromFilename(png.c_str(), GENERIC_WRITE)) &&
           SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
           SUCCEEDED(enc->Initialize(s.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) &&
           SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(td.Width, td.Height)) &&
           SUCCEEDED(frame->SetPixelFormat(&fmt)) && SUCCEEDED(frame->WritePixels(td.Height, td.Width * 3, (UINT)rgb.size(), rgb.data())) &&
           SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit());
}

} // namespace gfx
