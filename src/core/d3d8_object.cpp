#include "d3d8_object.hpp"

#include <windows.h>
#include <unknwn.h> // IUnknown: WIN32_LEAN_AND_MEAN leaves it out

#include <atomic>
#include <new>

#include "graphics.hpp"
#include "imports.hpp"

namespace vanacore::d3d8 {
namespace {

constexpr GUID kIDirect3D8 = {0x1DD9E8DA, 0x1C77, 0x4D40, {0xB0, 0xCF, 0x98, 0xFE, 0xFD, 0xFF, 0x95, 0x12}};

// IDirect3D8's methods in the DirectX 8 SDK's order; the enumerations are DWORDs
struct IDirect3D8 : IUnknown {
    virtual HRESULT __stdcall RegisterSoftwareDevice(void* initialize) = 0;
    virtual UINT __stdcall GetAdapterCount() = 0;
    virtual HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, void* identifier) = 0;
    virtual UINT __stdcall GetAdapterModeCount(UINT adapter) = 0;
    virtual HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT mode, void* out) = 0;
    virtual HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, void* mode) = 0;
    virtual HRESULT __stdcall CheckDeviceType(UINT adapter, DWORD type, DWORD display, DWORD back_buffer, BOOL windowed) = 0;
    virtual HRESULT __stdcall CheckDeviceFormat(UINT adapter, DWORD type, DWORD display, DWORD usage, DWORD resource, DWORD format) = 0;
    virtual HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, DWORD type, DWORD format, BOOL windowed, DWORD samples) = 0;
    virtual HRESULT __stdcall CheckDepthStencilMatch(UINT adapter, DWORD type, DWORD display, DWORD target, DWORD depth) = 0;
    virtual HRESULT __stdcall GetDeviceCaps(UINT adapter, DWORD type, void* caps) = 0;
    virtual HMONITOR __stdcall GetAdapterMonitor(UINT adapter) = 0;
    virtual HRESULT __stdcall CreateDevice(UINT adapter, DWORD type, HWND focus, DWORD flags, void* params, void** device) = 0;
};

class Direct3D8 final : public IDirect3D8 {
public:
    explicit Direct3D8(IDirect3D8* real) : real_(real) {}

    HRESULT __stdcall QueryInterface(REFIID id, void** out) override
    {
        if (out != nullptr && (id == IID_IUnknown || id == kIDirect3D8)) {
            *out = static_cast<IDirect3D8*>(this);
            AddRef();
            return S_OK;
        }
        return real_->QueryInterface(id, out);
    }
    ULONG __stdcall AddRef() override { return ++references_; }
    ULONG __stdcall Release() override
    {
        const ULONG left = --references_;
        if (left == 0) {
            real_->Release();
            delete this;
        }
        return left;
    }
    HRESULT __stdcall RegisterSoftwareDevice(void* initialize) override { return real_->RegisterSoftwareDevice(initialize); }
    UINT __stdcall GetAdapterCount() override { return real_->GetAdapterCount(); }
    HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, void* identifier) override
    {
        return real_->GetAdapterIdentifier(adapter, flags, identifier);
    }
    UINT __stdcall GetAdapterModeCount(UINT adapter) override { return real_->GetAdapterModeCount(adapter); }
    HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT mode, void* out) override
    {
        return real_->EnumAdapterModes(adapter, mode, out);
    }
    HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, void* mode) override
    {
        return real_->GetAdapterDisplayMode(adapter, mode);
    }
    HRESULT __stdcall CheckDeviceType(UINT adapter, DWORD type, DWORD display, DWORD back_buffer, BOOL windowed) override
    {
        return real_->CheckDeviceType(adapter, type, display, back_buffer, windowed);
    }
    HRESULT __stdcall CheckDeviceFormat(UINT adapter, DWORD type, DWORD display, DWORD usage, DWORD resource, DWORD format) override
    {
        return real_->CheckDeviceFormat(adapter, type, display, usage, resource, format);
    }
    HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, DWORD type, DWORD format, BOOL windowed, DWORD samples) override
    {
        return real_->CheckDeviceMultiSampleType(adapter, type, format, windowed, samples);
    }
    HRESULT __stdcall CheckDepthStencilMatch(UINT adapter, DWORD type, DWORD display, DWORD target, DWORD depth) override
    {
        return real_->CheckDepthStencilMatch(adapter, type, display, target, depth);
    }
    HRESULT __stdcall GetDeviceCaps(UINT adapter, DWORD type, void* caps) override { return real_->GetDeviceCaps(adapter, type, caps); }
    HMONITOR __stdcall GetAdapterMonitor(UINT adapter) override { return real_->GetAdapterMonitor(adapter); }
    HRESULT __stdcall CreateDevice(UINT adapter, DWORD type, HWND focus, DWORD flags, void* params, void** device) override
    {
        return real_->CreateDevice(adapter, type, focus, flags, params, device); // overlay.cpp's hook, in real's vtable
    }

private:
    ~Direct3D8() = default;

    IDirect3D8* real_;
    std::atomic<ULONG> references_{1};
};

// Whether `name` is d3d8.dll while the game's Direct3D 8 is VanaCore's own
bool not_the_games(const wchar_t* name)
{
    return name != nullptr && (_wcsicmp(name, L"d3d8.dll") == 0 || _wcsicmp(name, L"d3d8") == 0) &&
           (graphics::active() || graphics::d3d9_active());
}

HMODULE WINAPI get_module_handle_w(LPCWSTR name)
{
    if (not_the_games(name)) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return nullptr;
    }
    return GetModuleHandleW(name);
}

HMODULE WINAPI get_module_handle_a(LPCSTR name)
{
    wchar_t wide[16] = {}; // a longer name isn't d3d8.dll's: it doesn't fit, and stays empty
    if (name != nullptr && MultiByteToWideChar(CP_ACP, 0, name, -1, wide, 16) != 0 && not_the_games(wide)) {
        SetLastError(ERROR_MOD_NOT_FOUND);
        return nullptr;
    }
    return GetModuleHandleA(name);
}

} // namespace

void addon_library(HMODULE module)
{
    // Not Windows' own (ffi.load("user32")), nor one mapped as data
    wchar_t path[MAX_PATH] = {}, windows[MAX_PATH] = {};
    if (module == nullptr || (reinterpret_cast<ULONG_PTR>(module) & 3) != 0 || GetModuleFileNameW(module, path, MAX_PATH) == 0)
        return;
    const UINT length = GetSystemWindowsDirectoryW(windows, MAX_PATH);
    if (length == 0 || length >= MAX_PATH || _wcsnicmp(path, windows, length) == 0)
        return;
    void* was = nullptr; // always kernel32's: called by name above
    imports::hook(module, "KERNEL32.dll", "GetModuleHandleA", reinterpret_cast<void*>(&get_module_handle_a), &was);
    imports::hook(module, "KERNEL32.dll", "GetModuleHandleW", reinterpret_cast<void*>(&get_module_handle_w), &was);
}

void* wrap_direct3d(void* real)
{
    auto* wrapped = new (std::nothrow) Direct3D8(static_cast<IDirect3D8*>(real));
    return wrapped != nullptr ? static_cast<IDirect3D8*>(wrapped) : real;
}

} // namespace vanacore::d3d8
