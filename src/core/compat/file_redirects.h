// Windows' file functions as an addon or a plugin calls them, each path in them where VanaCore has it. Part of ashita\paths.cpp (the
// Ashita addons': VanaCore.Core.dll's own imports) and windower\host.cpp (a Windower plugin's), which include it once each, in
// their anonymous namespace, after their own WidePath and NarrowPath: a path as it was given and what it's going to be used for
// (Use), and get(), where it really is.

// CreateFile's access and disposition: whether it only reads
Use use_of(DWORD access, DWORD disposition)
{
    constexpr DWORD kChanges = GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA | DELETE;
    return (access & kChanges) == 0 && disposition == OPEN_EXISTING ? Use::read : Use::change;
}

// (cppcheck takes WidePath(path).get() for a dangling temporary: it lasts the call, and no hook keeps one)
// cppcheck-suppress-begin danglingTempReference
#define ORIGINAL(name) decltype(&::name) g_##name = &::name

ORIGINAL(CreateFileA);
ORIGINAL(CreateFileW);
// Windows 8's, looked up so VanaCore.Core.dll loads on Windows 7 (hook() sets it from the import it replaces)
decltype(&::CreateFile2) g_CreateFile2 =
    reinterpret_cast<decltype(&::CreateFile2)>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateFile2"));
ORIGINAL(GetFileAttributesA);
ORIGINAL(GetFileAttributesW);
ORIGINAL(GetFileAttributesExA);
ORIGINAL(GetFileAttributesExW);
ORIGINAL(FindFirstFileA);
ORIGINAL(FindFirstFileW);
ORIGINAL(FindFirstFileExA);
ORIGINAL(FindFirstFileExW);
ORIGINAL(CreateDirectoryA);
ORIGINAL(CreateDirectoryW);
ORIGINAL(RemoveDirectoryA);
ORIGINAL(RemoveDirectoryW);
ORIGINAL(DeleteFileA);
ORIGINAL(DeleteFileW);
ORIGINAL(MoveFileExA);
ORIGINAL(MoveFileExW);
ORIGINAL(CopyFileA);
ORIGINAL(CopyFileW);
ORIGINAL(SetFileAttributesA);
ORIGINAL(SetFileAttributesW);

HANDLE WINAPI create_file_a(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
                            HANDLE templ)
{
    return g_CreateFileA(NarrowPath(path, use_of(access, disposition)).get(), access, share, security, disposition, flags, templ);
}
HANDLE WINAPI create_file_w(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
                            HANDLE templ)
{
    return g_CreateFileW(WidePath(path, use_of(access, disposition)).get(), access, share, security, disposition, flags, templ);
}
HANDLE WINAPI create_file_2(LPCWSTR path, DWORD access, DWORD share, DWORD disposition, LPCREATEFILE2_EXTENDED_PARAMETERS extended)
{
    return g_CreateFile2(WidePath(path, use_of(access, disposition)).get(), access, share, disposition, extended);
}
DWORD WINAPI get_file_attributes_a(LPCSTR path)
{
    return g_GetFileAttributesA(NarrowPath(path, Use::read).get());
}
DWORD WINAPI get_file_attributes_w(LPCWSTR path)
{
    return g_GetFileAttributesW(WidePath(path, Use::read).get());
}
BOOL WINAPI get_file_attributes_ex_a(LPCSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info)
{
    return g_GetFileAttributesExA(NarrowPath(path, Use::read).get(), level, info);
}
BOOL WINAPI get_file_attributes_ex_w(LPCWSTR path, GET_FILEEX_INFO_LEVELS level, LPVOID info)
{
    return g_GetFileAttributesExW(WidePath(path, Use::read).get(), level, info);
}
HANDLE WINAPI find_first_file_a(LPCSTR path, LPWIN32_FIND_DATAA data)
{
    return g_FindFirstFileA(NarrowPath(path, Use::read).get(), data);
}
HANDLE WINAPI find_first_file_w(LPCWSTR path, LPWIN32_FIND_DATAW data)
{
    return g_FindFirstFileW(WidePath(path, Use::read).get(), data);
}
HANDLE WINAPI find_first_file_ex_a(LPCSTR path, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS search, LPVOID filter,
                                   DWORD flags)
{
    return g_FindFirstFileExA(NarrowPath(path, Use::read).get(), level, data, search, filter, flags);
}
HANDLE WINAPI find_first_file_ex_w(LPCWSTR path, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS search, LPVOID filter,
                                   DWORD flags)
{
    return g_FindFirstFileExW(WidePath(path, Use::read).get(), level, data, search, filter, flags);
}
BOOL WINAPI create_directory_a(LPCSTR path, LPSECURITY_ATTRIBUTES security)
{
    return g_CreateDirectoryA(NarrowPath(path).get(), security);
}
BOOL WINAPI create_directory_w(LPCWSTR path, LPSECURITY_ATTRIBUTES security)
{
    return g_CreateDirectoryW(WidePath(path).get(), security);
}
BOOL WINAPI remove_directory_a(LPCSTR path)
{
    return g_RemoveDirectoryA(NarrowPath(path).get());
}
BOOL WINAPI remove_directory_w(LPCWSTR path)
{
    return g_RemoveDirectoryW(WidePath(path).get());
}
BOOL WINAPI delete_file_a(LPCSTR path)
{
    return g_DeleteFileA(NarrowPath(path).get());
}
BOOL WINAPI delete_file_w(LPCWSTR path)
{
    return g_DeleteFileW(WidePath(path).get());
}
BOOL WINAPI move_file_ex_a(LPCSTR from, LPCSTR to, DWORD flags)
{
    return g_MoveFileExA(NarrowPath(from).get(), NarrowPath(to).get(), flags);
}
BOOL WINAPI move_file_ex_w(LPCWSTR from, LPCWSTR to, DWORD flags)
{
    return g_MoveFileExW(WidePath(from).get(), WidePath(to).get(), flags);
}
BOOL WINAPI copy_file_a(LPCSTR from, LPCSTR to, BOOL fail)
{
    return g_CopyFileA(NarrowPath(from).get(), NarrowPath(to).get(), fail);
}
BOOL WINAPI copy_file_w(LPCWSTR from, LPCWSTR to, BOOL fail)
{
    return g_CopyFileW(WidePath(from).get(), WidePath(to).get(), fail);
}
BOOL WINAPI set_file_attributes_a(LPCSTR path, DWORD attributes)
{
    return g_SetFileAttributesA(NarrowPath(path).get(), attributes);
}
BOOL WINAPI set_file_attributes_w(LPCWSTR path, DWORD attributes)
{
    return g_SetFileAttributesW(WidePath(path).get(), attributes);
}

// `module`'s imports of them from `dll` pointed at these. How many it had.
int hook_files(HMODULE module, const char* dll)
{
    int hooked = 0;
#define HOOK(name, replacement) hooked += imports::hook(module, dll, #name, &replacement, g_##name) ? 1 : 0
    HOOK(CreateFileA, create_file_a);
    HOOK(CreateFileW, create_file_w);
    HOOK(CreateFile2, create_file_2);
    HOOK(GetFileAttributesA, get_file_attributes_a);
    HOOK(GetFileAttributesW, get_file_attributes_w);
    HOOK(GetFileAttributesExA, get_file_attributes_ex_a);
    HOOK(GetFileAttributesExW, get_file_attributes_ex_w);
    HOOK(FindFirstFileA, find_first_file_a);
    HOOK(FindFirstFileW, find_first_file_w);
    HOOK(FindFirstFileExA, find_first_file_ex_a);
    HOOK(FindFirstFileExW, find_first_file_ex_w);
    HOOK(CreateDirectoryA, create_directory_a);
    HOOK(CreateDirectoryW, create_directory_w);
    HOOK(RemoveDirectoryA, remove_directory_a);
    HOOK(RemoveDirectoryW, remove_directory_w);
    HOOK(DeleteFileA, delete_file_a);
    HOOK(DeleteFileW, delete_file_w);
    HOOK(MoveFileExA, move_file_ex_a);
    HOOK(MoveFileExW, move_file_ex_w);
    HOOK(CopyFileA, copy_file_a);
    HOOK(CopyFileW, copy_file_w);
    HOOK(SetFileAttributesA, set_file_attributes_a);
    HOOK(SetFileAttributesW, set_file_attributes_w);
#undef HOOK
    return hooked;
}
// cppcheck-suppress-end danglingTempReference
