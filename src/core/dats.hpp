#pragma once

#include <cstdint>
#include <string>
#include <vector>

// FFXI's data files (DATs), found by file id the way the game finds them: each ROM folder's
// VTABLE says whether it has the file, its FTABLE where (ROM<n>\<folder>\<file>.DAT). Through
// pivot's overlays, as the game gets them (tables and DATs). Any thread.
namespace vanacore::dats {

// The FFXI folder the game runs from (FFXiMain.dll's), with a trailing backslash; empty before
// FFXiMain.dll is loaded.
std::wstring ffxi_folder();

// DAT `file_id`'s full path (an overlay's when one has it), or empty if no table has it.
std::wstring path(std::uint32_t file_id);
// The same under the FFXI folder ("ROM2\12\107.DAT"), or empty.
std::wstring rom_path(std::uint32_t file_id);

// Reads DAT `file_id`. False if it isn't there, or there isn't the memory for it (the log says so).
bool read(std::uint32_t file_id, std::vector<std::uint8_t>& out);
// The same without its textures and meshes, which are nearly all of a zone's: its sections one after another as in the file, for
// what only looks at its effects, environments and places.
bool read_without_models(std::uint32_t file_id, std::vector<std::uint8_t>& out);

// DAT `file_id` read a piece at a time, for what needs a large one's textures or meshes: no more of it is in memory than what's
// asked for. Not ok() when it isn't there, or is 256 MB or more.
class Pieces {
public:
    explicit Pieces(std::uint32_t file_id);
    ~Pieces();
    Pieces(const Pieces&) = delete;
    Pieces& operator=(const Pieces&) = delete;
    bool ok() const { return m_file != nullptr; }
    std::size_t size() const { return m_size; }
    // `length` bytes from `at` into `out`. False if they aren't there. Throws std::bad_alloc.
    bool get(std::size_t at, std::size_t length, std::vector<std::uint8_t>& out) const;

private:
    void* m_file = nullptr;
    std::size_t m_size = 0;
};

// The file id of a zone's model DAT (its models, collision, lines and weather; xi-tools' zone_file_id): 100 + the zone below
// 0x100, 0x147B3 + (zone - 0x100) from there. A Mog House's room has one of its own: zone_casters::model_file.
constexpr std::uint32_t zone_model(int zone)
{
    return zone < 0x100 ? 100u + static_cast<std::uint32_t>(zone) : 0x147B3u + static_cast<std::uint32_t>(zone - 0x100);
}

// Reads the file at `path` (up to 256 MB) whole. False if it can't.
bool read_file(const std::wstring& path, std::vector<std::uint8_t>& out);

} // namespace vanacore::dats
