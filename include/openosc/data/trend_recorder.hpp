#pragma once
#include "openosc/data/fat_file.hpp"
#include "openosc/data/session_log.hpp"
#include "openosc/data/status.hpp"
#include "openosc/data/trend_graph.hpp"
#include "openosc/storage/filesystem.hpp"
#include <cstddef>
#include <cstdint>

namespace openosc {
// The Recorder (GitHub #592): one scalar (a DMM reading or one Scope measurement, about 3 Hz) into
// /openosc/LOGS/RECnnnnn.CSV, with a rolling live plot of the last LiveSpanUs and, after stop(), a
// file-backed view navigated by zoom, pan and cursor that reads the file in bounded slices.
//
// File ("OpenOSC recorder 1", one line a row, CRLF):
//   # OpenOSC recorder 1
//   # source=<source>          (as given to begin(): the caller's key, e.g. "dmm" or "scope.ch1.freq")
//   # unit=<unit>              (SI: "V", "A", "Ohm", "Hz", "%", "degC", ...)
//   time_us,value,status
//   0,1.2345e+0,ok             (time: microseconds since begin(); value: SI, 9 significant digits)
//   333012,,overload           (no value cell without an Ok status)
//   # end=manual,elapsed_us=60000000,rows=180,values=179
// Each row holds until the next one (zero-order hold); the last until elapsed_us. Rows are only what
// sample() was given: a repeated status without a value is written once (it holds), a value always.
// A source silent for silenceUs gets one no_data row at its last row + silenceUs (no value invented).
// The trailer is missing from a .TMP that a shutdown or an I/O error left; its last row then ends it.
//
// Storage: FatDataFile (.TMP, renamed after a CRC-verified commit). FatFs's own sector window buffers
// the rows; the file is synced every SyncUs and once it takes a new cluster (FatDataFile::grown).
// Recording stops as storage_full before the volume's free space falls below
// FatDataFile::FreeHeadroom + MarginBytes, or at MaximumBytes (the commit's read stays bounded as for
// DMM sessions), with its trailer, then commits.
//
// Memory: fixed, no heap of its own (sizeof is about 8 KiB on the MCU, see the static_assert in the
// .cpp); meant to be placed on the LVGL heap by the Recorder view for as long as it shows.
//
// Main loop: service(nowUs) on every pass. It does at most one bounded slice of file work
// (a commit step or SliceBytes of reading), plus the periodic sync. Times are the caller's
// monotonic microseconds. Sample times come from the source and may precede the last service().
class TrendRecorder {
public:
    enum class State : uint8_t {
        Idle,       // Nothing: before begin(), after cancel(), or a failure with nothing to show.
        Preview,    // Live graph in RAM only. No filesystem access.
        Recording,  // Rows go to the file; graph() rolls over the last LiveSpanUs.
        Committing, // Stopped: trailer written, the commit verifies and renames in slices.
        Loading,    // The view reads the file (index pass of an opened file, then a window pass).
        Viewing,    // graph() shows the navigator's window of the file; zoom, pan, cursor work.
        Failed,     // status() says why. path(): the .TMP that holds what was written (open() views it).
    };
    // What graph(), cursor and readout show. Live while recording; the file window otherwise.
    struct Readout {
        bool valid = false;           // A column (or the live latest row) to show.
        uint64_t startUs = 0, endUs = 0; // The column's time (live latest: the row's time, twice).
        float minimum = 0, maximum = 0;  // With TrendBin::Value; a single held value: equal.
        uint16_t samples = 0;
        uint8_t flags = 0;               // TrendBin flags.
    };
    struct Latest {
        bool valid = false;  // A row was recorded.
        uint64_t timeUs = 0; // Since begin().
        double value = 0;    // Only with status Ok (full precision, as written).
        dmm::LogStatus status = dmm::LogStatus::NoData;
    };

    static constexpr const char *Prefix = "REC";
    static constexpr const char *Magic = "# OpenOSC recorder 1";
    static constexpr const char *Header = "time_us,value,status";
    static constexpr uint64_t LiveSpanUs = 60000000;   // The live plot: the last minute.
    static constexpr uint64_t SilenceUs = 2000000;     // As dmm::SessionLog::SilenceUs.
    static constexpr uint64_t SyncUs = 60000000;       // Each sync rewrites directory and FAT blocks: NOR wear.
    static constexpr uint64_t MaximumBytes = dmm::LogSettings::MaximumBytes; // 4 MiB: about 14 h at 3 Hz.
    static constexpr uint32_t MarginBytes = 32768;     // Free space kept above FatDataFile::FreeHeadroom.
    static constexpr unsigned LiveRows = 256;          // Rows the live plot keeps: 60 s up to about 4 Hz.
    static constexpr unsigned SourceBytes = 32, UnitBytes = 12, PathBytes = 40;
    static constexpr unsigned LineBytes = 96, Chunk = 512, SliceBytes = 4096, Checkpoints = 128;
    static constexpr unsigned ValueDigits = 9;

    explicit TrendRecorder(Filesystem &fs);
    ~TrendRecorder(); // cancel(): a recording in progress keeps its .TMP.
    TrendRecorder(const TrendRecorder &) = delete;
    TrendRecorder &operator=(const TrendRecorder &) = delete;

    void preview(uint64_t nowUs, uint64_t silenceUs = SilenceUs);
    bool live() const { return state_ == State::Preview || recording(); }
    // Live only (GitHub #681): the graph stops following, so a cursor can read its columns, while every
    // row is still taken and, when recording, written. No second graph: the release rebuilds this one
    // from the live ring. False outside live or when nothing changes. A new preview or record, and the
    // end of a record, release it.
    bool freeze(bool on);
    bool frozen() const { return frozen_ && live(); }
    // A new record from nowUs into the next free RECnnnnn. Any view or failure before it is dropped.
    // source/unit: short ASCII (UTF-8 kept), cut to SourceBytes-1/UnitBytes-1; line breaks become '_'.
    // False with status(): Busy (committing or loading), InvalidArgument, NoSpace, IoError, Overflow.
    // silenceUs: 0 never writes a no_data row on its own (the caller passes NoData).
    bool begin(const char *source, const char *unit, uint64_t nowUs, uint64_t silenceUs = SilenceUs);
    // A new reading at nowUs. Ignored unless recording, or at a time not after the last row. A value
    // that is not finite with status Ok is written as no_reading. Value ignored for other statuses.
    void sample(uint64_t nowUs, double value, dmm::LogStatus status = dmm::LogStatus::Ok);
    // Ends the record at nowUs: its trailer, then the commit (service()), then the view of the whole
    // file (Viewing, fitted). False unless recording.
    bool stop(uint64_t nowUs, dmm::LogEnd end = dmm::LogEnd::Manual);
    void service(uint64_t nowUs);
    // Stops everything at once, no commit: a recording's .TMP stays with every row written (f_close
    // flushes it), unless keep is false (deleted). A view's file is closed. Safe in any state.
    void cancel(bool keep = true);
    // A saved record (RECnnnnn.CSV, or a .TMP left by a shutdown or an error) into the view: an index
    // pass, then the whole record fitted (Loading, then Viewing). False while recording or committing
    // (Busy), for an empty or too long path (InvalidArgument), or when it does not open (Failed, IoError).
    // A file that is not a recorder file fails the pass (Failed, Unsupported).
    bool open(const char *path);

    State state() const { return state_; }
    bool recording() const { return state_ == State::Recording; }
    bool busy() const { return state_ == State::Committing || state_ == State::Loading; } // Work in service().
    bool held() const { return state_ == State::Committing || state_ == State::Loading || state_ == State::Viewing; }
    unsigned progress() const; // Of Committing or Loading, 0..100.
    // Recording: Busy. Then Ok, or why it ended or failed: NoSpace (storage_full), IoError,
    // Unsupported (open(): not a recorder file), InvalidArgument, Overflow (no free number).
    DataStatus status() const { return status_; }
    dmm::LogEnd end() const { return end_; } // How the shown record ended (None: still running or unknown).
    const char *path() const { return path_; } // The record's path (.CSV; .TMP when that is what stays).
    const char *source() const { return source_; }
    const char *unit() const { return unit_; }
    uint64_t elapsedUs() const;  // Recording: to the latest nowUs; else the record's length.
    uint32_t count() const { return values_; } // Ok values recorded (or read by the index pass).
    uint32_t rows() const { return rows_; }    // Every row.
    uint32_t invalid() const { return invalid_; } // open(): lines that did not parse (skipped).
    uint64_t bytes() const { return bytes_; }  // Recording: bytes written so far.
    Latest latest() const { return latest_; }

    // The graph and its revision (changes whenever graph() or the cursor changed: redraw then).
    const TrendGraph &graph() const { return graph_; }
    uint32_t revision() const { return revision_; }
    bool range(float &low, float &high) const { return graph_.range(low, high); }

    // Navigation: Viewing only (false otherwise, or when nothing changed). zoom > 0 in (half the
    // span), < 0 out; pan by half windows; cursor by columns (pans a quarter past an edge); fit the whole
    // record. A changed window starts a window pass (Loading) that service() reads in slices.
    // The cursor also moves over a frozen live graph, from its oldest row to its newest moment.
    bool zoom(int direction);
    bool pan(int direction);
    bool cursor(int columns);
    bool fit();
    const dmm::TrendNavigator &navigator() const { return navigator_; }
    unsigned cursorColumn() const { return frozen() ? liveCursor_ : navigator_.cursorColumn(); }
    // Viewing or frozen: the cursor's column. Live: the latest row (its time, its value as min and max).
    Readout readout() const;

private:
    struct Checkpoint { uint32_t offset = 0, timeMs = 0; };
    // Writing.
    bool appendCsv(uint64_t timeUs, double value, dmm::LogStatus &status);
    bool writeRow(uint64_t timeUs, double value, dmm::LogStatus status);
    void startLive(uint64_t nowUs, uint64_t silenceUs);
    bool writeLine(const char *line, size_t length);
    void finishRecording(uint64_t nowUs, dmm::LogEnd end);
    void failRecording();
    bool storageLow();
    void remember(uint64_t timeUs, double value, dmm::LogStatus status); // The live ring.
    void refreshLive(bool force);
    unsigned knownColumn(bool newest) const;
    // Reading.
    void note(uint32_t offset, uint64_t timeUs); // A row start for the checkpoint table.
    bool openReader(const char *path);
    void closeReader();
    void startWindow();
    void readSlice();
    void line(const char *text, size_t length, uint32_t offset, uint32_t next);
    void finishPass();
    void failView(DataStatus status);
    void temporaryPath(); // path_ to the .TMP that FatDataFile kept.
    bool navigable() const;
    void changed() { ++revision_; }

    Filesystem &fs_;
    FatDataFile file_;
    FIL reader_{};
    State state_ = State::Idle;
    DataStatus status_ = DataStatus::NoData;
    dmm::LogEnd end_ = dmm::LogEnd::None;
    bool readerOpen_ = false, indexing_ = false, overlong_ = false, ended_ = false, magic_ = false, header_ = false;
    char path_[PathBytes]{}, source_[SourceBytes]{}, unit_[UnitBytes]{};
    // Record.
    uint64_t startUs_ = 0, nowUs_ = 0, lastRowUs_ = 0, endUs_ = 0, silenceUs_ = SilenceUs, syncedUs_ = 0;
    uint64_t bytes_ = 0;
    uint32_t rows_ = 0, values_ = 0, invalid_ = 0;
    bool hasRow_ = false;
    dmm::LogStatus lastStatus_ = dmm::LogStatus::NoData;
    Latest latest_;
    // Live ring (milliseconds since begin, the value as a float, the status).
    uint32_t liveMs_[LiveRows]{};
    float liveValue_[LiveRows]{};
    uint8_t liveStatus_[LiveRows]{};
    unsigned liveFirst_ = 0, liveCount_ = 0;
    uint64_t liveTick_ = UINT64_MAX; // The live column of the latest time drawn (UINT64_MAX: redraw).
    bool frozen_ = false;            // freeze(): graph_ stays as drawn, liveCursor_ reads it.
    uint16_t liveCursor_ = 0;
    // Checkpoints: row starts by time, every stride_-th row, thinned when full.
    Checkpoint checkpoints_[Checkpoints];
    unsigned checkpointCount_ = 0;
    uint32_t stride_ = 1, commitSteps_ = 0;
    // Pass state.
    uint32_t fileSize_ = 0, position_ = 0, passStart_ = 0, passEnd_ = 0, dataStart_ = 0, lineStart_ = 0, lineLength_ = 0;
    bool previous_ = false, done_ = false;
    uint64_t previousUs_ = 0, lastFileUs_ = 0;
    double previousValue_ = 0;
    dmm::LogStatus previousStatus_ = dmm::LogStatus::NoData;
    char line_[LineBytes]{};
    char chunk_[Chunk]{};
    dmm::TrendNavigator navigator_;
    TrendGraph graph_;
    uint32_t revision_ = 0;
};
} // namespace openosc
