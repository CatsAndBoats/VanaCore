#include "d3d8_object.hpp"

#include <windows.h>
#include <unknwn.h> // IUnknown: WIN32_LEAN_AND_MEAN leaves it out

#include <atomic>
#include <new>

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

} // namespace

void* wrap_direct3d(void* real)
{
    auto* wrapped = new (std::nothrow) Direct3D8(static_cast<IDirect3D8*>(real));
    return wrapped != nullptr ? static_cast<IDirect3D8*>(wrapped) : real;
}

} // namespace vanacore::d3d8
