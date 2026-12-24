#pragma once
#include "openosc/data/status.hpp"
#include "openosc/storage/filesystem.hpp"
#include "openosc/update/crc32.hpp"

namespace openosc {
class FatDataFile {
public:
    static constexpr uint32_t FreeHeadroom = 8192;
    static constexpr uint32_t EraseBytes = 4096; // The NOR erase block.
    explicit FatDataFile(Filesystem &fs) : fs_(fs) {}
    ~FatDataFile();
    bool begin(const char *directory, const char *prefix, const char *extension, uint64_t reserveBytes);
    bool write(const void *data, size_t bytes); // A short write (the volume full) is NoSpace.
    // A file of unknown final size (the waveform CSV.gz): written only while the bytes, and a cluster
    // they may start, leave FreeHeadroom of the volume free (the physical count), else NoSpace.
    bool writeWithinHeadroom(const void *data, size_t bytes);
    bool sync(); // The size so far reaches the directory: a power cut keeps the .TMP's data.
    // The file has taken a cluster since the last sync. The FAT can reach the NOR before the directory
    // entry covers that cluster, and a power cut then leaves a volume that needs a repair: sync soon.
    // Clusters below a NOR erase block count once a block's worth of data is written (NOR wear).
    bool grown() const;
    bool commit();
    DataStatus commitStep();
    void cancel(bool keep = false); // keep: the .TMP stays (written data survives); else it is deleted.
    void discard(); // Also a .TMP a failure or cancel(true) kept: deleted, nothing of it stays.
    const char *path() const { return final_; }
    DataStatus status() const { return status_; }

private:
    bool fail(DataStatus status);
    uint32_t clusterBytes() const; // Of the open file's volume.
    Filesystem &fs_;
    FIL file_{};
    bool open_ = false, verifying_ = false, staged_ = false; // staged_: the .TMP exists (until renamed or deleted).
    DWORD syncedCluster_ = 0; // The file's last cluster at the last sync (0: none).
    uint64_t bytes_ = 0, syncedBytes_ = 0, verifiedBytes_ = 0;
    Crc32 crc_, verified_;
    char final_[96]{}, temporary_[96]{};
    DataStatus status_ = DataStatus::NoData;
};
} // namespace openosc
