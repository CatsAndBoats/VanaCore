#pragma once

#include <windows.h>

// PlayOnline's own sounds (its music and its menus' sounds), muted ([client] retail.mute, default 1). app.dll (appEU.dll)
// makes its DirectSound device through its import of DirectSoundCreate8 (DSOUND.dll ordinal 11); that import is pointed
// here, and app.dll is handed a device that is its real one with each sound buffer it makes held at silence
// (DSBVOLUME_MIN), whatever volume it asks for. Nothing is changed in Windows (its Volume Mixer keeps pol.exe's volume as
// it was), and FINAL FANTASY XI, which makes a device of its own through FFXiMain.dll's import, is never touched.
namespace vanacore::polsound {

// Called as app.dll (appEU.dll) loads, before it makes its device.
void on_app(HMODULE module);

} // namespace vanacore::polsound
