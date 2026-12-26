#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "system.hpp"

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <immintrin.h>
#include <intrin.h>

#include <string>

namespace launcher {

// 1903 is the first Windows 10 where programs can use UTF-8 file names, which
// imbk.exe relies on.
static bool windowsOk() {
    OSVERSIONINFOW v{};
    v.dwOSVersionInfoSize = sizeof v;
    const auto get = (LONG(WINAPI*)(OSVERSIONINFOW*))(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    return !get || get(&v) != 0 || v.dwMajorVersion > 10 || (v.dwMajorVersion == 10 && v.dwBuildNumber >= 18362);
}

// The game is compiled with /arch:AVX2, which also stands for FMA and BMI.
static bool processorOk() {
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 7) return false;
    __cpuid(r, 1);
    constexpr int kFma = 1 << 12, kOsSave = 1 << 27, kAvx = 1 << 28;
    if ((r[2] & (kFma | kOsSave | kAvx)) != (kFma | kOsSave | kAvx)) return false;
    if ((_xgetbv(0) & 6) != 6) return false;  // Windows keeps the wide registers
    __cpuidex(r, 7, 0);
    constexpr int kBmi1 = 1 << 3, kAvx2 = 1 << 5, kBmi2 = 1 << 8;
    return (r[1] & (kBmi1 | kAvx2 | kBmi2)) == (kBmi1 | kAvx2 | kBmi2);
}

// The same request as the game's: the default card, feature level 11_0. Windows'
// own software renderer accepts it too, but is far too slow.
static bool graphicsOk() {
    const HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!d3d12 || !dxgi) return false;
    const auto create = (PFN_D3D12_CREATE_DEVICE)(void*)GetProcAddress(d3d12, "D3D12CreateDevice");
    const auto factory = (HRESULT(WINAPI*)(REFIID, void**))(void*)GetProcAddress(dxgi, "CreateDXGIFactory1");
    if (!create || !factory) return false;
    IDXGIFactory4* f = nullptr;
    ID3D12Device* device = nullptr;
    bool ok = false;
    if (SUCCEEDED(create(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        ok = true;
        IDXGIAdapter1* a = nullptr;
        DXGI_ADAPTER_DESC1 d{};
        if (SUCCEEDED(factory(IID_PPV_ARGS(&f))) && SUCCEEDED(f->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(&a)))) {
            if (SUCCEEDED(a->GetDesc1(&d))) ok = !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE);
            a->Release();
        }
        if (f) f->Release();
        device->Release();
    }
    return ok;
}

Parts checkRpcs3Parts() {
    wchar_t dir[MAX_PATH] = L"";
    GetSystemDirectoryW(dir, MAX_PATH);
    const auto there = [&](const wchar_t* name) {
        return GetFileAttributesW((std::wstring(dir) + L"\\" + name).c_str()) != INVALID_FILE_ATTRIBUTES;
    };
    for (const wchar_t* name : {L"msvcp140.dll", L"msvcp140_1.dll", L"msvcp140_2.dll", L"vcruntime140.dll", L"vcruntime140_1.dll", L"concrt140.dll"})
        if (!there(name)) return Parts::NoRuntime;
    return there(L"vulkan-1.dll") ? Parts::Fine : Parts::NoVulkan;
}

Pc checkPc() {
    if (!windowsOk()) return Pc::OldWindows;
    if (!processorOk()) return Pc::OldProcessor;
    return graphicsOk() ? Pc::Fine : Pc::NoGraphics;
}

} // namespace launcher
