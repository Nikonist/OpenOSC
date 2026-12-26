#include "openosc/storage/volume_guard.hpp"
#include "openosc/platform/watchdog.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace openosc {
namespace {
constexpr uint8_t FolderName[] = {'O', 'P', 'E', 'N', 'O', 'S', 'C'};
bool folder(const uint8_t* entry) { return entry[0] != 0xe5 && (entry[11] & 0x18) == 0x10; }
bool longName(const uint8_t* entry) { return entry[0] != 0xe5 && (entry[11] & 0x3f) == 0x0f; }
// A cut erase only sets bits. Accept one or two set bits in the seven letters, with the
// eighth character and the extension still spaces: any other change may be the user's.
bool erasedFolderName(const uint8_t* entry) {
    if (std::memcmp(entry + 7, "    ", 4)) return false;
    unsigned bits = 0;
    for (unsigned i = 0; i < 7; ++i) {
        if ((entry[i] & FolderName[i]) != FolderName[i]) return false;
        bits += unsigned(__builtin_popcount(entry[i] ^ FolderName[i]));
    }
    return bits == 1 || bits == 2;
}
} // namespace

bool VolumeGuard::add(uint32_t sector) {
    auto& m = work_.current;
    if (m.count >= Capacity || sector >= disk_.sectorCount()) return false;
    m.entries[m.count++].sector = sector;
    return true;
}

// Index complete files only. The checked FAT supplies the chain, including fragmentation.
// Settings and calibration take priority over optional external fonts.
bool VolumeGuard::files(uint32_t cluster, bool fonts) {
    const auto& g = checker_.geometry();
    while (g.validCluster(cluster)) {
        if (!read(g.clusterSector(cluster), work_.source)) return false;
        for (unsigned p = 0; p < Block; p += 32) {
            const auto* entry = work_.source + p;
            if (!entry[0]) return true;
            if (entry[0] == 0xe5 || (entry[11] & 0x18)) continue;
            if (std::memcmp(entry + 8, fonts ? "FNT" : "JSO", 3)) continue;
            if (fonts && std::memcmp(entry, "LNG-", 4) && std::memcmp(entry, "CJK-", 4)) continue;
            const uint32_t size = fat::Volume::u32(entry + 28);
            if (!size || size > (Capacity - work_.current.count) * Block) continue;
            uint32_t file = fat::Volume::u16(entry + 26);
            for (unsigned n = 0; n < size; n += Block) {
                if (!g.validCluster(file) || !add(g.clusterSector(file)) || !checker_.next(file, file)) return false;
            }
            if (file < g.eoc()) return false;
        }
        if (!checker_.next(cluster, cluster)) return false;
    }
    return cluster >= g.eoc();
}

bool VolumeGuard::collect() {
    const auto& g = checker_.geometry();
    if (!stockGeometry()) return false;
    auto& m = work_.current;
    m = {};
    m.magic = Magic;
    m.volume = journal_.volume_.fingerprint;
    m.sequence = journal_.record_.sequence;
    m.rootSequence = journal_.rootSequence_;
    m.fingerprint = checker_.report().fingerprint;
    uint32_t root = 0;
    bool end = false;
    for (unsigned i = 0; i < g.rootSectors; ++i) {
        const auto sector = g.rootSector + i;
        if (!add(sector) || !read(sector, work_.source)) return false;
        for (unsigned p = 0; p < Block && !end; p += 32) {
            const auto* entry = work_.source + p;
            if (!entry[0]) end = true;
            if (std::memcmp(entry, "OPENOSC    ", 11)) continue;
            if (root || (entry[11] & 0x18) != 0x10) return false;
            root = fat::Volume::u16(entry + 26);
        }
    }
    if (root) {
        if (!g.validCluster(root) || !read(g.clusterSector(root), work_.source)) return false;
        // The dot entries include the directory creation time, its own cluster and its parent.
        m.identity = Crc32::compute(work_.source, 64);
    }
    uint32_t dirs[4]{};
    end = false;
    while (!end && g.validCluster(root)) {
        if (!read(g.clusterSector(root), work_.source)) return false;
        for (unsigned p = 0; p < Block; p += 32) {
            const auto* entry = work_.source + p;
            if (!entry[0]) { end = true; break; }
            if ((entry[11] & 0x18) != 0x10) continue;
            const auto cluster = fat::Volume::u16(entry + 26);
            if (!std::memcmp(entry, "SETTINGS   ", 11)) dirs[0] = cluster;
            if (!std::memcmp(entry, "SETCOPY    ", 11)) dirs[1] = cluster;
            if (!std::memcmp(entry, "CALIBR~", 7)) dirs[2] = cluster;
            if (!std::memcmp(entry, "FONTS      ", 11)) dirs[3] = cluster;
        }
        if (!checker_.next(root, root)) return false;
    }
    for (unsigned i = 0; i < 3; ++i) if (dirs[i] && !files(dirs[i], false)) return false;
    m.fonts = m.count;
    if (dirs[3] && !files(dirs[3], true)) return false;
    for (unsigned i = 0; i < m.count; ++i) {
        auto& e = m.entries[i];
        if (!read(e.sector, work_.source)) return false;
        e.crc = Crc32::compute(work_.source, Block);
        Watchdog::progress();
    }
    indexed_ = true;
    return true;
}

bool VolumeGuard::save(unsigned bank) {
    const auto base = BlockJournal::bank(bank);
    auto& nor = disk_.nor_;
    auto& m = work_.current;
    m.generation = bank_ < 0 ? 1 : work_.saved.generation + 1;
    m.crc = Crc32::compute(&m, offsetof(Manifest, crc));
    // Keep the previous bank intact. Invalidate the target first, then publish the
    // checksummed index only after every payload block has been read back.
    if (!journal_.clearMetadata(base)) return false;
    for (unsigned i = 0; i < m.count; ++i) {
        const auto& e = m.entries[i];
        if (!read(e.sector, work_.source) || Crc32::compute(work_.source, Block) != e.crc
            || !nor.writeSector(base + m.offset(i), work_.source)) return false;
        Watchdog::progress();
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(&m);
    for (unsigned p = 256; p < sizeof m; p += 256)
        if (!nor.programPage(base + p, bytes + p, std::min<unsigned>(256, sizeof m - p))) return false;
    // The first page, containing the magic and generation, is the commit marker.
    return nor.programPage(base, bytes, 256);
}

bool VolumeGuard::checkpoint() {
    auto& m = work_.current;
    if ((!indexed_ || m.sequence != journal_.record_.sequence || m.fingerprint != checker_.report().fingerprint)
        && !collect()) return false;
    const auto& old = work_.saved;
    if (bank_ >= 0 && old.rootSequence == m.rootSequence && old.sequence == m.sequence
        && old.fingerprint == m.fingerprint && old.fonts == m.fonts && old.count == m.count
        && !std::memcmp(m.entries, old.entries, m.count * sizeof(Entry))) return true;
    // The tree has passed its check and the journal protects every write without the banks. A chip that
    // cannot store a checkpoint loses the automatic repair only: the drive stays writable (#744).
    store();
    return true;
}

bool VolumeGuard::store() {
    if (!sealed_) {
        // A format erases the seal and leaves the banks: discard their manifests before sealing them again.
        for (unsigned i = 0; i < 2; ++i) {
            const auto address = BlockJournal::bank(i);
            uint32_t magic;
            if (!disk_.nor_.read(address, &magic, sizeof magic)) return false;
            if (magic == Magic && !journal_.clearMetadata(address)) return false;
        }
        if (!disk_.nor_.programPage(SealAddress, reinterpret_cast<const uint8_t*>(&Seal), sizeof Seal)) return false;
    }
    const unsigned next = bank_ == 0 ? 1 : 0;
    if (save(next)) return true;
    // A worn sector rules out its bank. The other one then holds the only generation, updated in place.
    Watchdog::expect(BothBanksMs);
    return save(1 - next);
}

// Discussion #665: a cut erase of a root block can set bits in the OPENOSC folder's short name.
// The tree still checks clean, so the firmware would start with defaults beside the lost folder.
// Only on initial entry, after a clean check, with the journal active and the banks selected.
// Returns true when nothing qualifies (the volume is left as it is) or after the rename.
bool VolumeGuard::repairName() {
    const auto& g = checker_.geometry();
    if (!stockGeometry()) return false;
    // One candidate in the whole root, no entry already named OPENOSC (whatever its type), and
    // no long name attached to the candidate, which would make it a name the user chose.
    int block = -1;
    unsigned offset = 0;
    uint8_t entry[32];
    bool attached = false, end = false;
    for (unsigned i = 0; i < g.rootSectors && !end; ++i) {
        if (!read(g.rootSector + i, work_.source)) return false;
        for (unsigned p = 0; p < Block; p += 32) {
            const auto* e = work_.source + p;
            if (!e[0]) { end = true; break; }
            if (e[0] != 0xe5 && !std::memcmp(e, "OPENOSC    ", 11)) return true;
            if (!longName(e) && folder(e) && erasedFolderName(e)) {
                if (block >= 0 || attached) return true;
                block = int(i);
                offset = p;
                std::memcpy(entry, e, sizeof entry);
            }
            attached = longName(e);
        }
    }
    if (block < 0) return true;
    const uint32_t cluster = fat::Volume::u16(entry + 26);
    if (fat::Volume::u16(entry + 20) || fat::Volume::u32(entry + 28) || !g.validCluster(cluster)) return true;
    // Its own dot entries, then the directories the application always keeps there.
    if (!read(g.clusterSector(cluster), work_.source)) return false;
    const auto* dot = work_.source;
    if (!rootDirectory(dot, cluster)) return true;
    const uint32_t identity = Crc32::compute(dot, 64);
    uint8_t expected[32];
    std::memcpy(expected, entry, sizeof expected);
    std::memcpy(expected, FolderName, sizeof FolderName);
    const uint32_t sector = g.rootSector + unsigned(block);
    using History = BlockJournal::EntryHistory;
    const auto history = journal_.entryHistory(sector * Block, offset, expected, entry, work_.source);
    if (history == History::Error) return false;
    if (history == History::Changed) return true;
    if (bank_ >= 0 && work_.saved.rootSequence == journal_.rootSequence_) {
        if (!load(unsigned(block))) return false;
        if (identity != work_.saved.identity
            || std::memcmp(work_.candidate + offset, expected, sizeof expected)) return true;
    } else {
        // A stale checkpoint requires independent confirmation from the journal.
        // With no checkpoint yet, require the application's complete folder layout.
        if (bank_ >= 0 && history != History::Original) return true;
        unsigned layout = 0;
        end = false;
        for (uint32_t c = cluster; !end && g.validCluster(c);) {
            if (!read(g.clusterSector(c), work_.source)) return false;
            for (unsigned p = 0; p < Block; p += 32) {
                const auto* e = work_.source + p;
                if (!e[0]) { end = true; break; }
                if (!folder(e)) continue;
                if (!std::memcmp(e, "UPDATE     ", 11)) layout |= 1;
                if (!std::memcmp(e, "SETTINGS   ", 11)) layout |= 2;
                if (!std::memcmp(e, "UI         ", 11)) layout |= 4;
                if (!std::memcmp(e, "CALIBR~", 7) && !std::memcmp(e + 8, "   ", 3)) layout |= 8;
            }
            if (!end && !checker_.next(c, c)) return false;
        }
        if (layout != 15) return true;
    }
    if (!read(sector, work_.candidate) || std::memcmp(work_.candidate + offset, entry, sizeof entry)) return false;
    std::memcpy(work_.candidate + offset, FolderName, sizeof FolderName);
    // The renamed block passes the full check before it is written through the journal.
    return apply(sector);
}
} // namespace openosc
