#pragma once
#include "openosc/storage/filesystem.hpp"
#include "openosc/ui/images/browser.hpp"
#include <cstdint>

namespace openosc {
// The saved QC logs, made by Nikonist: /openosc/LOGS/QCnnnnn.CSV, newest number first, a page of five at
// a time, and one file's checks (number, PASS or FAIL, the value) a page at a time. A file is read in
// place, never whole: opening it counts its rows and notes where every 32nd starts, a page seeks there
// and reads at most 32 lines. The controller allocates one only while the QC files panel is open.
class QcFileBrowser {
public:
    static constexpr unsigned Rows = 5, MaxFiles = 200, Stride = 32, MaxCheckpoints = 512, NameBytes = 16;
    static constexpr uint32_t MaxViewRows = Stride * MaxCheckpoints; // The working log is saved before it gets longer.
    explicit QcFileBrowser(bool fahrenheit = false) : fahrenheit_(fahrenheit) {}
    ~QcFileBrowser() { close(); }
    bool refresh(); // The directory again; false when it cannot be read (error()).
    bool move(int direction);
    bool eraseSelected();
    unsigned eraseAll(); // How many were erased.
    unsigned count() const { return count_; }
    const char *selectedName();
    bool open();
    void close();
    bool viewing() const { return viewing_; }
    uint32_t checks() const { return rows_; }
    bool moveCheck(int delta); // True when the page or the selection changed.
    bool atLastCheck() const { return rows_ && selectedRow_ + 1 == rows_; }
    uint32_t firstCheck() const { return pageFirst_; }
    unsigned pageChecks() const { return pageVisible_; }
    ui::ImageList list() const;
    const char *name() const { return opened_; }
    const char *error() const { return error_; }
    static bool parseName(const char *name, uint32_t &number);

private:
    bool path(uint32_t number, char *output, size_t capacity) const;
    bool readPage(uint32_t first);
    void parse(unsigned slot, char *line);
    uint32_t numbers_[MaxFiles]{};
    unsigned count_ = 0, selected_ = 0;
    FIL file_{};
    bool viewing_ = false, fileOpen_ = false, fahrenheit_ = false;
    uint32_t rows_ = 0, selectedRow_ = 0, pageFirst_ = 0;
    unsigned pageVisible_ = 0;
    uint32_t checkpoints_[MaxCheckpoints]{};
    char opened_[NameBytes + 1]{};
    mutable char names_[Rows][24]{};
    mutable char values_[Rows][48]{};
    const char *error_ = nullptr;
};
} // namespace openosc
