// [graphics] dlss.exe. An include unit of graphics.cpp (its namespace, read and resolve); it is no file of its own.
#pragma once

// The program DLSS, DLSS 5, FSR and frame generation run in: VanaCore.Dlss.exe, or the player's own ([graphics] dlss.exe,
// docs\dlss-handler.md) where it's there. Read once: a change takes the game's next start.
const std::wstring& dlss_exe()
{
    static const std::wstring exe = [] {
        const std::wstring own = g_dir + L"\\dlss\\VanaCore.Dlss.exe", set = read(L"graphics", L"dlss.exe");
        if (set.empty())
            return own;
        const std::wstring path = resolve(set);
        const DWORD attributes = GetFileAttributesW(path.c_str());
        const bool there = path.size() < MAX_PATH && attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
        log::write(there ? L"Graphics: DLSS and FSR run in a custom .exe: %ls ([graphics] dlss.exe)"
                         : L"Graphics: the custom DLSS .exe isn't there, or its path is too long: %ls ([graphics] dlss.exe); VanaCore's runs",
                   path.c_str());
        vanacore_gfx_set_dlss_custom(there ? 1 : 0);
        return there ? path : own;
    }();
    return exe;
}
