// Direct3D 11 for the launcher: device, the background scene (scene.hlsl.inc)
// and image files through WIC.
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

struct HWND__;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace gfx {

struct Image {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    explicit operator bool() const { return w > 0 && h > 0; }
};

// PNG or any other format Windows can decode. Needs COM on the calling thread.
Image decode(const std::vector<std::uint8_t>& file);
// Cuts away fully transparent borders.
Image trim(const Image& in);

// Constants of the scene shader, same layout as its cbuffer. Sizes in pixels.
struct Scene {
    float res[2] = {}, time = 0, unit = 1;
    float artMap[4] = {};
    float logoRect[4] = {};
    float slab[4] = {};
    float slabState[4] = {};  // hover, press, enabled, opacity
    float hole[4] = {};
    float column = 0, artMix = 0, logoMix = 0, heat = 0;
    float dim = 0, pad[3] = {};
};
static_assert(sizeof(Scene) % 16 == 0);

bool init(HWND__* hwnd);           // false: no usable Direct3D 11
void shutdown();
ID3D11Device* device();
ID3D11DeviceContext* context();

void resize(int w, int h);
void setArt(const Image& img);     // empty image: none
void setLogo(const Image& img);

// Draws the scene and leaves the target bound for Dear ImGui.
void beginFrame(const Scene& scene);
// False when the device was lost and everything must be created again.
bool present(bool vsync);

// Off-screen rendering for `--capture`.
bool beginCapture(int w, int h);
void drawCapture(const Scene& scene);
bool endCapture(const std::filesystem::path& png);

} // namespace gfx
