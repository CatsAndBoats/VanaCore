#include "polsound.hpp"

#include <windows.h>

#include <mmreg.h>
#include <mmsystem.h>

#include <dsound.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <set>

#include "imports.hpp"
#include "log.hpp"

namespace vanacore::polsound {
namespace {

using CreateFunction = HRESULT(WINAPI*)(LPCGUID, LPDIRECTSOUND8*, LPUNKNOWN);
CreateFunction g_create = nullptr; // DirectSoundCreate8 as app.dll's import had it

class Buffer;

// The buffers handed to app.dll, so one it passes back (DuplicateSoundBuffer) is known for one of ours
std::mutex g_lock;
std::set<IDirectSoundBuffer*> g_buffers;

// A secondary buffer of PlayOnline's, held at silence. The volume app.dll asks for is kept and answered (GetVolume), never
// set. IDirectSoundBuffer and IDirectSoundBuffer8 are this one object (the second only adds three methods at the end).
class Buffer final : public IDirectSoundBuffer8 {
public:
    explicit Buffer(IDirectSoundBuffer* real) : real_(real)
    {
        real_->QueryInterface(IID_IDirectSoundBuffer8, reinterpret_cast<void**>(&real8_));
        real_->SetVolume(DSBVOLUME_MIN);
        std::lock_guard<std::mutex> hold(g_lock);
        g_buffers.insert(this);
    }

    IDirectSoundBuffer* real() const { return real_; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID* object) override
    {
        if (object == nullptr)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDirectSoundBuffer) ||
            (IsEqualIID(riid, IID_IDirectSoundBuffer8) && real8_ != nullptr)) {
            AddRef();
            *object = static_cast<IDirectSoundBuffer8*>(this);
            return S_OK;
        }
        return real_->QueryInterface(riid, object); // 3D position, notifications: nothing that sets a volume
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --refs_;
        if (left == 0) {
            {
                std::lock_guard<std::mutex> hold(g_lock);
                g_buffers.erase(this);
            }
            if (real8_ != nullptr)
                real8_->Release();
            real_->Release();
            delete this;
        }
        return left;
    }

    HRESULT STDMETHODCALLTYPE GetCaps(LPDSBCAPS caps) override { return real_->GetCaps(caps); }
    HRESULT STDMETHODCALLTYPE GetCurrentPosition(LPDWORD play, LPDWORD write) override
    {
        return real_->GetCurrentPosition(play, write);
    }
    HRESULT STDMETHODCALLTYPE GetFormat(LPWAVEFORMATEX format, DWORD size, LPDWORD written) override
    {
        return real_->GetFormat(format, size, written);
    }
    HRESULT STDMETHODCALLTYPE GetVolume(LPLONG volume) override
    {
        if (volume == nullptr)
            return DSERR_INVALIDPARAM;
        *volume = volume_;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPan(LPLONG pan) override { return real_->GetPan(pan); }
    HRESULT STDMETHODCALLTYPE GetFrequency(LPDWORD frequency) override { return real_->GetFrequency(frequency); }
    HRESULT STDMETHODCALLTYPE GetStatus(LPDWORD status) override { return real_->GetStatus(status); }
    HRESULT STDMETHODCALLTYPE Initialize(LPDIRECTSOUND device, LPCDSBUFFERDESC desc) override
    {
        return real_->Initialize(device, desc);
    }
    HRESULT STDMETHODCALLTYPE Lock(DWORD offset, DWORD bytes, LPVOID* part1, LPDWORD bytes1, LPVOID* part2,
                                   LPDWORD bytes2, DWORD flags) override
    {
        return real_->Lock(offset, bytes, part1, bytes1, part2, bytes2, flags);
    }
    HRESULT STDMETHODCALLTYPE Play(DWORD reserved, DWORD priority, DWORD flags) override
    {
        return real_->Play(reserved, priority, flags);
    }
    HRESULT STDMETHODCALLTYPE SetCurrentPosition(DWORD position) override
    {
        return real_->SetCurrentPosition(position);
    }
    HRESULT STDMETHODCALLTYPE SetFormat(LPCWAVEFORMATEX format) override { return real_->SetFormat(format); }
    HRESULT STDMETHODCALLTYPE SetVolume(LONG volume) override
    {
        if (volume < DSBVOLUME_MIN || volume > DSBVOLUME_MAX)
            return DSERR_INVALIDPARAM;
        volume_ = volume;
        return DS_OK;
    }
    HRESULT STDMETHODCALLTYPE SetPan(LONG pan) override { return real_->SetPan(pan); }
    HRESULT STDMETHODCALLTYPE SetFrequency(DWORD frequency) override { return real_->SetFrequency(frequency); }
    HRESULT STDMETHODCALLTYPE Stop() override { return real_->Stop(); }
    HRESULT STDMETHODCALLTYPE Unlock(LPVOID part1, DWORD bytes1, LPVOID part2, DWORD bytes2) override
    {
        return real_->Unlock(part1, bytes1, part2, bytes2);
    }
    HRESULT STDMETHODCALLTYPE Restore() override { return real_->Restore(); }

    HRESULT STDMETHODCALLTYPE SetFX(DWORD count, LPDSEFFECTDESC effects, LPDWORD results) override
    {
        return real8_ != nullptr ? real8_->SetFX(count, effects, results) : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE AcquireResources(DWORD flags, DWORD count, LPDWORD results) override
    {
        return real8_ != nullptr ? real8_->AcquireResources(flags, count, results) : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE GetObjectInPath(REFGUID object, DWORD index, REFGUID riid, LPVOID* out) override
    {
        return real8_ != nullptr ? real8_->GetObjectInPath(object, index, riid, out) : E_NOINTERFACE;
    }

private:
    ~Buffer() = default;

    IDirectSoundBuffer* real_;
    IDirectSoundBuffer8* real8_ = nullptr;
    std::atomic<ULONG> refs_{1};
    std::atomic<LONG> volume_{DSBVOLUME_MAX};
};

// What app.dll is handed from DirectSoundCreate8: its real device, whose secondary buffers come back as Buffers. The
// primary buffer (the device's output format) is handed back as it is: a volume set on it isn't PlayOnline's sound.
class Device final : public IDirectSound8 {
public:
    explicit Device(IDirectSound8* real) : real_(real) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID* object) override
    {
        if (object == nullptr)
            return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDirectSound) ||
            IsEqualIID(riid, IID_IDirectSound8)) {
            AddRef();
            *object = static_cast<IDirectSound8*>(this);
            return S_OK;
        }
        return real_->QueryInterface(riid, object);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG left = --refs_;
        if (left == 0) {
            real_->Release();
            delete this;
        }
        return left;
    }

    HRESULT STDMETHODCALLTYPE CreateSoundBuffer(LPCDSBUFFERDESC desc, LPDIRECTSOUNDBUFFER* out, LPUNKNOWN outer) override
    {
        if (desc == nullptr || out == nullptr || (desc->dwFlags & DSBCAPS_PRIMARYBUFFER) != 0 || outer != nullptr ||
            desc->dwSize > sizeof(DSBUFFERDESC))
            return real_->CreateSoundBuffer(desc, out, outer);
        // A buffer made without volume control couldn't be set to silence: it's made with it
        DSBUFFERDESC with = {};
        std::memcpy(&with, desc, desc->dwSize);
        with.dwFlags |= DSBCAPS_CTRLVOLUME;
        IDirectSoundBuffer* real = nullptr;
        const HRESULT hr = real_->CreateSoundBuffer(&with, &real, nullptr);
        *out = SUCCEEDED(hr) && real != nullptr ? new Buffer(real) : real;
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetCaps(LPDSCAPS caps) override { return real_->GetCaps(caps); }
    HRESULT STDMETHODCALLTYPE DuplicateSoundBuffer(LPDIRECTSOUNDBUFFER original, LPDIRECTSOUNDBUFFER* out) override
    {
        bool ours = false;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            ours = original != nullptr && g_buffers.count(original) != 0;
        }
        if (!ours || out == nullptr)
            return real_->DuplicateSoundBuffer(original, out);
        IDirectSoundBuffer* real = nullptr;
        const HRESULT hr = real_->DuplicateSoundBuffer(static_cast<Buffer*>(original)->real(), &real);
        *out = SUCCEEDED(hr) && real != nullptr ? new Buffer(real) : real;
        return hr;
    }
    HRESULT STDMETHODCALLTYPE SetCooperativeLevel(HWND window, DWORD level) override
    {
        return real_->SetCooperativeLevel(window, level);
    }
    HRESULT STDMETHODCALLTYPE Compact() override { return real_->Compact(); }
    HRESULT STDMETHODCALLTYPE GetSpeakerConfig(LPDWORD config) override { return real_->GetSpeakerConfig(config); }
    HRESULT STDMETHODCALLTYPE SetSpeakerConfig(DWORD config) override { return real_->SetSpeakerConfig(config); }
    HRESULT STDMETHODCALLTYPE Initialize(LPCGUID device) override { return real_->Initialize(device); }
    HRESULT STDMETHODCALLTYPE VerifyCertification(LPDWORD certified) override
    {
        return real_->VerifyCertification(certified);
    }

private:
    ~Device() = default;

    IDirectSound8* real_;
    std::atomic<ULONG> refs_{1};
};

HRESULT WINAPI create(LPCGUID device, LPDIRECTSOUND8* out, LPUNKNOWN outer)
{
    const HRESULT hr = g_create(device, out, outer);
    if (FAILED(hr) || out == nullptr || *out == nullptr || outer != nullptr)
        return hr;
    *out = new Device(*out);
    static bool said = false;
    if (!said) {
        said = true;
        log::write(L"PlayOnline: its sounds are muted ([client] retail.mute=0 lets them play)");
    }
    return hr;
}

} // namespace

void on_app(HMODULE module)
{
    if (!imports::hook(module, "DSOUND.dll", "#11", &create, g_create))
        log::write(L"PlayOnline: app.dll's DirectSoundCreate8 isn't there; its sounds play");
}

} // namespace vanacore::polsound
