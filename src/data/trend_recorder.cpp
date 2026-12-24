#include "openosc/data/trend_recorder.hpp"
#include "openosc/data/decimal.hpp"
#include "openosc/storage/layout.hpp"
#include <cmath>
#include <cstring>
#include <initializer_list>

// The Recorder's file, live plot and file view (GitHub #592). No LVGL: the Recorder view draws graph().
namespace openosc {
#if defined(__arm__)
static_assert(sizeof(TrendRecorder) <= 12 * 1024, "The Recorder view places one on the LVGL heap");
#endif
namespace {
using dmm::LogStatus;
constexpr uint64_t LiveColumnUs = TrendRecorder::LiveSpanUs / TrendGraph::Columns;
static_assert(LiveColumnUs * TrendGraph::Columns == TrendRecorder::LiveSpanUs, "Whole live columns");
constexpr size_t TrailerBytes = TrendRecorder::LineBytes; // Kept free below MaximumBytes for the trailer.
constexpr uint32_t CommitStepBytes = 4096;                // FatDataFile::commitStep verifies 8 x 512 bytes.

// Text into a fixed field: control bytes become '_', a cut never leaves a partial UTF-8 sequence.
void copyField(char *output, size_t capacity, const char *text, size_t length) {
    size_t n = 0;
    while (n < length && n + 1 < capacity && text[n]) {
        const unsigned char c = static_cast<unsigned char>(text[n]);
        output[n] = c < 0x20 || c == 0x7f ? '_' : char(c);
        ++n;
    }
    if (n < length && text[n]) { // Cut: drop the last sequence if it may be incomplete.
        while (n && (static_cast<unsigned char>(output[n - 1]) & 0xC0) == 0x80) --n;
        if (n && static_cast<unsigned char>(output[n - 1]) >= 0xC0) --n;
    }
    output[n] = 0;
}
bool unsigned64(const char *text, size_t length, uint64_t &value) {
    if (!length || length > 19) return false;
    uint64_t v = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
        v = v * 10 + unsigned(text[i] - '0');
    }
    // Leave headroom for the navigator's time-to-column products even on a damaged file.
    if (v > UINT64_MAX / 1024) return false;
    value = v;
    return true;
}
bool startsWith(const char *text, size_t length, const char *prefix, size_t &skip) {
    skip = std::strlen(prefix);
    return length >= skip && !std::memcmp(text, prefix, skip);
}
// The fields of one row: time, value (may be empty), status.
bool parseRow(const char *text, size_t length, uint64_t &timeUs, double &value, LogStatus &status) {
    const char *end = text + length;
    const char *first = static_cast<const char *>(std::memchr(text, ',', length));
    if (!first) return false;
    const char *second = static_cast<const char *>(std::memchr(first + 1, ',', size_t(end - first - 1)));
    if (!second) return false;
    if (!unsigned64(text, size_t(first - text), timeUs)) return false;
    if (!dmm::logStatusFromKey(second + 1, size_t(end - second - 1), status)) return false;
    const size_t valueLength = size_t(second - first - 1);
    if (status != LogStatus::Ok) { value = 0; return valueLength == 0; }
    return dmm::SessionParser::number(first + 1, valueLength, value) && std::isfinite(value);
}
} // namespace

TrendRecorder::TrendRecorder(Filesystem &fs) : fs_(fs), file_(fs) { graph_.begin(0, LiveSpanUs); }
TrendRecorder::~TrendRecorder() { cancel(true); }

bool TrendRecorder::begin(const char *source, const char *unit, uint64_t nowUs, uint64_t silenceUs) {
    if (state_ == State::Recording || state_ == State::Committing) { status_ = DataStatus::Busy; return false; }
    if (!source || !*source) { status_ = DataStatus::InvalidArgument; return false; }
    closeReader();
    state_ = State::Idle;
    end_ = dmm::LogEnd::None;
    copyField(source_, sizeof source_, source, std::strlen(source));
    copyField(unit_, sizeof unit_, unit ? unit : "", unit ? std::strlen(unit) : 0);
    char header[sizeof "# OpenOSC recorder 1\r\n# source=\r\n# unit=\r\ntime_us,value,status\r\n" + SourceBytes + UnitBytes];
    size_t length = 0;
    for (const char *part : {Magic, "\r\n# source=", static_cast<const char *>(source_), "\r\n# unit=",
                             static_cast<const char *>(unit_), "\r\n", Header, "\r\n"}) {
        const size_t n = std::strlen(part);
        std::memcpy(header + length, part, n);
        length += n;
    }
    if (!file_.begin(storage::Layout::Logs, Prefix, "CSV", MarginBytes)) {
        status_ = file_.status();
        path_[0] = 0;
        changed();
        return false;
    }
    // Publish the temporary file's first cluster before buffering readings. A failed
    // first periodic sync would otherwise leave even the header unreferenced.
    if (!file_.write(header, length) || !file_.sync()) {
        status_ = file_.status();
        file_.discard();
        path_[0] = 0;
        changed();
        return false;
    }
    copyField(path_, sizeof path_, file_.path(), std::strlen(file_.path()));
    bytes_ = dataStart_ = uint32_t(length);
    checkpointCount_ = 0;
    stride_ = 1;
    commitSteps_ = 0;
    state_ = State::Recording;
    status_ = DataStatus::Busy;
    startLive(nowUs, silenceUs);
    return true;
}
void TrendRecorder::preview(uint64_t nowUs, uint64_t silenceUs) {
    if (recording() || state_ == State::Committing) return;
    cancel();
    state_ = State::Preview;
    status_ = DataStatus::NoData;
    end_ = dmm::LogEnd::None;
    path_[0] = source_[0] = unit_[0] = 0;
    bytes_ = 0;
    startLive(nowUs, silenceUs);
}
void TrendRecorder::startLive(uint64_t nowUs, uint64_t silenceUs) {
    startUs_ = nowUs_ = syncedUs_ = nowUs;
    silenceUs_ = silenceUs;
    rows_ = values_ = invalid_ = 0;
    lastRowUs_ = endUs_ = lastFileUs_ = 0;
    hasRow_ = ended_ = false;
    lastStatus_ = LogStatus::NoData;
    latest_ = Latest{};
    liveFirst_ = liveCount_ = 0;
    liveTick_ = UINT64_MAX;
    frozen_ = false;
    refreshLive(true);
}
bool TrendRecorder::freeze(bool on) {
    if (!live() || on == frozen_) return false;
    // The graph follows the clock in whole live columns: bring it to this moment, then stand on its
    // newest reading.
    if (on) {
        refreshLive(true);
        liveCursor_ = uint16_t(knownColumn(true));
    }
    frozen_ = on;
    if (!on) refreshLive(true);
    changed();
    return true;
}
// The oldest or the newest column the graph has anything for (column 0 without any).
unsigned TrendRecorder::knownColumn(bool newest) const {
    for (unsigned i = 0; i < TrendGraph::Columns; ++i) {
        const unsigned c = newest ? TrendGraph::Columns - 1 - i : i;
        if (graph_.column(c).flags) return c;
    }
    return 0;
}

bool TrendRecorder::storageLow() {
    return !fs_.refreshFree() || fs_.freeBytes() < FatDataFile::FreeHeadroom + MarginBytes;
}
bool TrendRecorder::writeLine(const char *line, size_t length) {
    if (!file_.write(line, length)) { failRecording(); return false; }
    bytes_ += length;
    return true;
}
bool TrendRecorder::appendCsv(uint64_t timeUs, double value, LogStatus &status) {
    char line[LineBytes];
    size_t n = Decimal::integer(timeUs, line, sizeof line);
    line[n++] = ',';
    if (status == LogStatus::Ok) {
        const size_t digits = Decimal::number(value, line + n, sizeof line - n, ValueDigits);
        if (!digits) status = LogStatus::NoReading; // Not finite: no value.
        n += digits;
    }
    line[n++] = ',';
    const char *key = dmm::logStatusKey(status);
    const size_t keyLength = std::strlen(key);
    std::memcpy(line + n, key, keyLength);
    n += keyLength;
    line[n++] = '\r';
    line[n++] = '\n';
    if (bytes_ + n + TrailerBytes > MaximumBytes || storageLow()) {
        finishRecording(nowUs_, dmm::LogEnd::StorageFull);
        return false;
    }
    const uint64_t offset = bytes_;
    if (!writeLine(line, n)) return false;
    note(uint32_t(offset), timeUs);
    return true;
}
bool TrendRecorder::writeRow(uint64_t timeUs, double value, LogStatus status) {
    if (recording() && !appendCsv(timeUs, value, status)) return false;
    ++rows_;
    if (status == LogStatus::Ok) ++values_;
    hasRow_ = true;
    lastRowUs_ = timeUs;
    lastStatus_ = status;
    latest_ = {true, timeUs, status == LogStatus::Ok ? value : 0, status};
    remember(timeUs, value, status);
    return true;
}
void TrendRecorder::sample(uint64_t nowUs, double value, LogStatus status) {
    if (!live() || nowUs < startUs_ || unsigned(status) >= unsigned(LogStatus::Count)) return;
    if (nowUs > nowUs_) nowUs_ = nowUs;
    const uint64_t t = nowUs - startUs_;
    if (hasRow_ && t <= lastRowUs_) return;
    if (status == LogStatus::Ok && !std::isfinite(value)) status = LogStatus::NoReading;
    // A status without a value holds like a value: its repeats add nothing to the record.
    if (status != LogStatus::Ok && hasRow_ && status == lastStatus_) { refreshLive(false); return; }
    if (writeRow(t, value, status)) refreshLive(false);
}
void TrendRecorder::finishRecording(uint64_t nowUs, dmm::LogEnd end) {
    const uint64_t t = nowUs > startUs_ ? nowUs - startUs_ : 0;
    end_ = end;
    endUs_ = t > lastRowUs_ ? t : lastRowUs_;
    char line[LineBytes];
    size_t n = 0;
    const auto text = [&](const char *part) { const size_t k = std::strlen(part); std::memcpy(line + n, part, k); n += k; };
    const auto number = [&](uint64_t value) { n += Decimal::integer(value, line + n, sizeof line - n); };
    text("# end="); text(dmm::logEndKey(end));
    text(",elapsed_us="); number(endUs_);
    text(",rows="); number(rows_);
    text(",values="); number(values_);
    text("\r\n");
    if (!writeLine(line, n)) return;
    state_ = State::Committing;
    commitSteps_ = 0;
    changed();
}
void TrendRecorder::failRecording() {
    endUs_ = nowUs_ - startUs_;
    status_ = file_.status() == DataStatus::Ok ? DataStatus::IoError : file_.status();
    temporaryPath();
    state_ = State::Failed;
    changed();
}
void TrendRecorder::temporaryPath() {
    const size_t n = std::strlen(path_);
    if (n > 4 && path_[n - 4] == '.') std::memcpy(path_ + n - 3, "TMP", 3);
}
bool TrendRecorder::stop(uint64_t nowUs, dmm::LogEnd end) {
    if (state_ != State::Recording) return false;
    if (nowUs > nowUs_) nowUs_ = nowUs;
    finishRecording(nowUs_, end == dmm::LogEnd::None ? dmm::LogEnd::Manual : end);
    return state_ == State::Committing;
}

void TrendRecorder::service(uint64_t nowUs) {
    if (nowUs > nowUs_) nowUs_ = nowUs;
    switch (state_) {
    case State::Preview:
    case State::Recording: {
        const uint64_t t = nowUs_ - startUs_;
        // A silent source: one no_data row where its last row's hold ends (from the start without any row).
        if (silenceUs_ && !(hasRow_ && lastStatus_ == LogStatus::NoData)) {
            const uint64_t from = hasRow_ ? lastRowUs_ + silenceUs_ : silenceUs_;
            if (t >= from && !writeRow(hasRow_ ? from : 0, 0, LogStatus::NoData)) return;
        }
        if (recording() && (nowUs_ - syncedUs_ >= SyncUs || file_.grown())) {
            syncedUs_ = nowUs_;
            if (!file_.sync()) { failRecording(); return; }
        }
        refreshLive(false);
        return;
    }
    case State::Committing: {
        const DataStatus result = file_.commitStep();
        ++commitSteps_;
        if (result == DataStatus::Busy) return;
        if (result != DataStatus::Ok) { // FatDataFile kept the .TMP, trailer included.
            status_ = result;
            temporaryPath();
            state_ = State::Failed;
            changed();
            return;
        }
        status_ = end_ == dmm::LogEnd::StorageFull ? DataStatus::NoSpace : DataStatus::Ok;
        ended_ = true;
        lastFileUs_ = lastRowUs_;
        if (!openReader(path_)) { failView(DataStatus::IoError); return; }
        indexing_ = false; // The checkpoints were noted while writing.
        navigator_.fit(0, endUs_);
        startWindow();
        return;
    }
    case State::Loading: readSlice(); return;
    default: return;
    }
}

void TrendRecorder::cancel(bool keep) {
    if (state_ == State::Recording || state_ == State::Committing) {
        if (state_ == State::Recording) endUs_ = nowUs_ - startUs_;
        file_.cancel(keep);
        if (keep) temporaryPath();
        else path_[0] = 0;
    }
    closeReader();
    if (state_ != State::Idle) { state_ = State::Idle; changed(); }
    if (status_ == DataStatus::Busy) status_ = DataStatus::NoData;
}

bool TrendRecorder::open(const char *path) {
    if (state_ == State::Recording || state_ == State::Committing) { status_ = DataStatus::Busy; return false; }
    if (!path || !*path || std::strlen(path) >= sizeof path_) { status_ = DataStatus::InvalidArgument; return false; }
    closeReader();
    copyField(path_, sizeof path_, path, std::strlen(path));
    source_[0] = unit_[0] = 0;
    end_ = dmm::LogEnd::None;
    rows_ = values_ = invalid_ = 0;
    endUs_ = lastFileUs_ = 0;
    bytes_ = 0;
    dataStart_ = 0;
    ended_ = magic_ = header_ = false;
    latest_ = Latest{};
    checkpointCount_ = 0;
    stride_ = 1;
    navigator_.fit(0, 1);
    graph_.begin(0, 1);
    if (!fs_.mounted() || !openReader(path_)) { failView(DataStatus::IoError); return false; }
    status_ = DataStatus::Busy;
    indexing_ = true;
    position_ = passStart_ = lineLength_ = 0;
    passEnd_ = fileSize_;
    overlong_ = previous_ = done_ = false;
    state_ = State::Loading;
    changed();
    return true;
}
bool TrendRecorder::openReader(const char *path) {
    closeReader();
    if (f_open(&reader_, path, FA_READ) != FR_OK) return false;
    readerOpen_ = true;
    if (f_size(&reader_) > MaximumBytes) { closeReader(); return false; }
    fileSize_ = uint32_t(f_size(&reader_));
    return true;
}
void TrendRecorder::closeReader() {
    if (readerOpen_) f_close(&reader_);
    readerOpen_ = false;
}
void TrendRecorder::failView(DataStatus status) {
    closeReader();
    status_ = status;
    state_ = State::Failed;
    changed();
}

// Row starts by time, every stride_-th row; a full table keeps every other entry and doubles the stride.
void TrendRecorder::note(uint32_t offset, uint64_t timeUs) {
    if (rows_ % stride_) return;
    if (checkpointCount_ == Checkpoints) {
        for (unsigned i = 0; i < Checkpoints / 2; ++i) checkpoints_[i] = checkpoints_[2 * i];
        checkpointCount_ = Checkpoints / 2;
        stride_ *= 2;
        if (rows_ % stride_) return;
    }
    const uint64_t ms = timeUs / 1000;
    checkpoints_[checkpointCount_++] = {offset, ms > UINT32_MAX ? UINT32_MAX : uint32_t(ms)};
}
void TrendRecorder::startWindow() {
    const uint64_t start = navigator_.startUs(), end = navigator_.endUs();
    graph_.begin(start, end);
    // The last checkpoint whose row is surely not after the window's start: its hold reaches into it.
    uint32_t offset = dataStart_;
    passEnd_ = fileSize_;
    for (unsigned i = 0; i < checkpointCount_; ++i) {
        const uint64_t floorUs = uint64_t(checkpoints_[i].timeMs) * 1000;
        if (floorUs + 1000 <= start) offset = checkpoints_[i].offset;
        if (floorUs > end) { passEnd_ = checkpoints_[i].offset; break; }
    }
    if (offset > fileSize_) offset = fileSize_;
    if (passEnd_ < offset) passEnd_ = fileSize_;
    if (f_lseek(&reader_, offset) != FR_OK) { failView(DataStatus::IoError); return; }
    position_ = passStart_ = offset;
    lineLength_ = 0;
    overlong_ = previous_ = done_ = false;
    state_ = State::Loading;
    changed();
}
void TrendRecorder::readSlice() {
    if (!readerOpen_) { failView(DataStatus::IoError); return; }
    uint32_t budget = SliceBytes;
    while (budget && !done_ && position_ < fileSize_) {
        uint32_t want = fileSize_ - position_;
        if (want > Chunk) want = Chunk;
        if (want > budget) want = budget;
        UINT got = 0;
        if (f_read(&reader_, chunk_, want, &got) != FR_OK || got != want) { failView(DataStatus::IoError); return; }
        for (uint32_t i = 0; i < got && !done_ && state_ == State::Loading; ++i) {
            const char c = chunk_[i];
            if (c == '\n') {
                size_t length = lineLength_;
                if (length && line_[length - 1] == '\r') --length;
                if (overlong_) { if (indexing_ && header_) ++invalid_; }
                else line(line_, length, lineStart_, position_ + i + 1);
                lineStart_ = position_ + i + 1;
                lineLength_ = 0;
                overlong_ = false;
            } else if (lineLength_ < sizeof line_) line_[lineLength_++] = c;
            else overlong_ = true;
        }
        if (state_ != State::Loading) return; // The index pass refused the file.
        position_ += got;
        budget -= got;
    }
    if (done_ || position_ >= fileSize_) finishPass();
}
// One complete line (without its line break) at `offset`; `next`: the offset after it. A last line
// without its line break (a write cut short) never reaches here: it may be incomplete.
void TrendRecorder::line(const char *text, size_t length, uint32_t offset, uint32_t next) {
    if (!length) return;
    if (text[0] == '#') {
        if (!indexing_) return;
        size_t skip = 0;
        if (!magic_) {
            if (length == std::strlen(Magic) && !std::memcmp(text, Magic, length)) magic_ = true;
            else failView(DataStatus::Unsupported);
            return;
        }
        if (startsWith(text, length, "# source=", skip)) copyField(source_, sizeof source_, text + skip, length - skip);
        else if (startsWith(text, length, "# unit=", skip)) copyField(unit_, sizeof unit_, text + skip, length - skip);
        else if (startsWith(text, length, "# end=", skip)) {
            const char *field = text + skip, *end = text + length;
            const char *comma = static_cast<const char *>(std::memchr(field, ',', size_t(end - field)));
            dmm::LogEnd how = dmm::LogEnd::None;
            if (dmm::logEndFromKey(field, size_t((comma ? comma : end) - field), how)) { end_ = how; ended_ = true; }
            for (const char *at = comma; at; at = static_cast<const char *>(std::memchr(at + 1, ',', size_t(end - at - 1)))) {
                const char *value = at + 1;
                const char *stop = static_cast<const char *>(std::memchr(value, ',', size_t(end - value)));
                size_t key = 0;
                if (startsWith(value, size_t((stop ? stop : end) - value), "elapsed_us=", key))
                    unsigned64(value + key, size_t((stop ? stop : end) - value - key), endUs_);
            }
        }
        return;
    }
    if (indexing_ && !magic_) { failView(DataStatus::Unsupported); return; }
    if (!header_ || !indexing_) {
        if (length == std::strlen(Header) && !std::memcmp(text, Header, length)) {
            if (indexing_) { header_ = true; dataStart_ = next; }
            return;
        }
        if (indexing_) { ++invalid_; return; } // A row before the header.
    }
    uint64_t t = 0;
    double value = 0;
    LogStatus status = LogStatus::NoData;
    if (!parseRow(text, length, t, value, status)) { if (indexing_) ++invalid_; return; }
    if (indexing_) {
        if (rows_ && t <= lastFileUs_) { ++invalid_; return; } // Rows run forward in time.
        note(offset, t);
        ++rows_;
        if (status == LogStatus::Ok) ++values_;
        lastFileUs_ = t;
        latest_ = {true, t, value, status};
        return;
    }
    if (previous_ && t <= previousUs_) return; // As the index pass: skipped.
    if (previous_) graph_.hold(previousUs_, t, previousValue_, previousStatus_);
    if (t >= navigator_.endUs()) { done_ = true; previous_ = false; return; }
    previous_ = true;
    previousUs_ = t;
    previousValue_ = value;
    previousStatus_ = status;
}
void TrendRecorder::finishPass() {
    if (indexing_) {
        indexing_ = false;
        if (!magic_ || !header_) { failView(DataStatus::Unsupported); return; }
        if (endUs_ < lastFileUs_ || !ended_) endUs_ = lastFileUs_;
        if (status_ == DataStatus::Busy) status_ = DataStatus::Ok;
        navigator_.fit(0, endUs_);
        startWindow();
        return;
    }
    if (previous_) graph_.hold(previousUs_, endUs_ > previousUs_ ? endUs_ : previousUs_, previousValue_, previousStatus_);
    previous_ = false;
    state_ = State::Viewing;
    changed();
}

bool TrendRecorder::navigable() const { return state_ == State::Viewing || (state_ == State::Loading && !indexing_); }
bool TrendRecorder::zoom(int direction) {
    if (!navigable() || !navigator_.zoom(direction)) return false;
    startWindow();
    return true;
}
bool TrendRecorder::pan(int direction) {
    if (!navigable() || !navigator_.pan(direction)) return false;
    startWindow();
    return true;
}
bool TrendRecorder::cursor(int columns) {
    if (frozen()) {
        // Within what the graph knows: neither before its oldest row nor past its newest moment.
        const int first = int(knownColumn(false)), last = int(knownColumn(true)), to = int(liveCursor_) + columns;
        const uint16_t column = uint16_t(to < first ? first : to > last ? last : to);
        if (column == liveCursor_) return false;
        liveCursor_ = column;
        changed();
        return true;
    }
    bool panned = false;
    if (!navigable() || !navigator_.cursor(columns, panned)) return false;
    if (panned) startWindow();
    else changed();
    return true;
}
bool TrendRecorder::fit() {
    if (!navigable()) return false;
    const uint64_t start = navigator_.startUs(), end = navigator_.endUs();
    const unsigned column = navigator_.cursorColumn();
    navigator_.fit(0, endUs_);
    if (navigator_.startUs() == start && navigator_.endUs() == end) {
        if (navigator_.cursorColumn() == column) return false;
        changed();
        return true;
    }
    startWindow();
    return true;
}

// The live ring: the rows of about the last minute, the newest held to the latest time.
void TrendRecorder::remember(uint64_t timeUs, double value, LogStatus status) {
    const unsigned at = (liveFirst_ + liveCount_) % LiveRows;
    const uint64_t ms = timeUs / 1000;
    liveMs_[at] = ms > UINT32_MAX ? UINT32_MAX : uint32_t(ms);
    liveValue_[at] = TrendBin::narrow(value);
    liveStatus_[at] = uint8_t(status);
    if (liveCount_ < LiveRows) ++liveCount_;
    else liveFirst_ = (liveFirst_ + 1) % LiveRows;
    liveTick_ = UINT64_MAX; // Redraw.
}
// The window: the last LiveSpanUs in whole live columns (the first minute: from the start), redrawn
// when a row arrived or the latest time entered another column.
void TrendRecorder::refreshLive(bool force) {
    if (!live() || frozen_) return;
    const uint64_t t = nowUs_ - startUs_, tick = t / LiveColumnUs;
    if (!force && tick == liveTick_) return;
    liveTick_ = tick;
    // A new recording should fill useful screen space within a few seconds.
    const uint64_t span = t < 10000000 ? 10000000 : t < 30000000 ? 30000000 : LiveSpanUs;
    const uint64_t end = t < span ? span : (tick + 1) * LiveColumnUs;
    graph_.begin(end - span, end);
    for (unsigned i = 0; i < liveCount_; ++i) {
        const unsigned k = (liveFirst_ + i) % LiveRows;
        const uint64_t from = uint64_t(liveMs_[k]) * 1000;
        const uint64_t to = i + 1 < liveCount_ ? uint64_t(liveMs_[(k + 1) % LiveRows]) * 1000 : t;
        graph_.hold(from, to, liveValue_[k], LogStatus(liveStatus_[k]));
    }
    changed();
}

uint64_t TrendRecorder::elapsedUs() const { return live() ? nowUs_ - startUs_ : endUs_; }
unsigned TrendRecorder::progress() const {
    if (state_ == State::Committing) {
        const uint64_t done = uint64_t(commitSteps_) * CommitStepBytes * 100 / (bytes_ ? bytes_ : 1);
        return done > 99 ? 99 : unsigned(done);
    }
    if (state_ != State::Loading) return state_ == State::Viewing ? 100 : 0;
    const uint32_t span = passEnd_ > passStart_ ? passEnd_ - passStart_ : 1;
    const uint64_t done = uint64_t(position_ > passStart_ ? position_ - passStart_ : 0) * 100 / span;
    return done > 99 ? 99 : unsigned(done);
}
TrendRecorder::Readout TrendRecorder::readout() const {
    Readout r;
    const auto column = [&](unsigned c) {
        const TrendBin &bin = graph_.column(c);
        return Readout{bin.flags != 0, graph_.columnStart(c), graph_.columnStart(c + 1), bin.minimum, bin.maximum, bin.samples, bin.flags};
    };
    if (frozen()) return column(liveCursor_);
    if (live()) {
        if (!latest_.valid) return r;
        const float v = TrendBin::narrow(latest_.value);
        r = {true, latest_.timeUs, latest_.timeUs, v, v, 1, uint8_t(TrendBin::flagOf(latest_.status) | TrendBin::Sample)};
        return r;
    }
    return state_ == State::Viewing ? column(navigator_.cursorColumn()) : r;
}
} // namespace openosc
