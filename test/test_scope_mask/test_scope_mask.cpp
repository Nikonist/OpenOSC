// Scope QC check (plot::MaskTest, CsvReference): the band around a reference, the check of a trace
// against it, the tolerances in divisions, percent and values, and a saved CSV drawn as a reference.
#include "openosc/ui/scope/mask_test.hpp"
#include <unity.h>
#include <cstdio>
#include <cstring>
#include <string>

using namespace openosc::plot;
void setUp() {}
void tearDown() {}
namespace {
Trace flat(int y, unsigned width = 300) {
    Trace t;
    t.enabled = true;
    for (unsigned x = 0; x < width; ++x) t.columns[x] = {int16_t(y), int16_t(y), int16_t(y), int16_t(y)};
    return t;
}
} // namespace

void test_band_and_check() {
    static MaskTest mask;
    const Trace reference = flat(100);
    TEST_ASSERT_TRUE(mask.build(reference, 0, 300, 5, 0));
    TEST_ASSERT_EQUAL_INT(95, mask.low(10));
    TEST_ASSERT_EQUAL_INT(105, mask.high(10));
    Trace same = flat(103);
    TEST_ASSERT_TRUE(mask.check(same, 0, 300).pass);
    Trace spike = flat(100);
    spike.columns[150].a = 80; // A glitch 20 rows up in one column.
    const auto r = mask.check(spike, 0, 300);
    TEST_ASSERT_FALSE(r.pass);
    TEST_ASSERT_EQUAL_UINT(1, r.outside);
    TEST_ASSERT_EQUAL_INT(150, r.first);
    TEST_ASSERT_TRUE(mask.marked(150));
    TEST_ASSERT_FALSE(mask.marked(149));
    TEST_ASSERT_FALSE(mask.check(flat(100), 10, 300).pass); // The position offset moves it out.
    TEST_ASSERT_TRUE(mask.check(flat(90), 10, 300).pass);   // ... or back in.
}
void test_horizontal_tolerance_and_gaps() {
    static MaskTest mask;
    Trace step = flat(150);
    for (unsigned x = 100; x < 300; ++x) step.columns[x] = {50, 50, 50, 50};
    step.columns[100] = {150, 150, 50, 50}; // The edge.
    TEST_ASSERT_TRUE(mask.build(step, 0, 300, 3, 4));
    Trace late = step; // The edge 3 columns later: inside +-4.
    for (unsigned x = 100; x < 103; ++x) late.columns[x] = {150, 150, 150, 150};
    late.columns[103] = {150, 150, 50, 50};
    TEST_ASSERT_TRUE(mask.check(late, 0, 300).pass);
    Trace later = step; // 6 columns later: outside.
    for (unsigned x = 100; x < 106; ++x) later.columns[x] = {150, 150, 150, 150};
    TEST_ASSERT_FALSE(mask.check(later, 0, 300).pass);
    Trace partial = flat(100, 50); // A reference with no columns past 50: nothing checked there.
    TEST_ASSERT_TRUE(mask.build(partial, 0, 300, 2, 0));
    TEST_ASSERT_EQUAL_INT(MaskTest::None, mask.low(200));
    TEST_ASSERT_TRUE(mask.check(flat(10), 0, 300).pass == false);
    Trace empty;
    TEST_ASSERT_FALSE(mask.build(empty, 0, 300, 2, 0));
}
void test_tolerances() {
    ScopeQcSettings s;
    MaskGeometry g;
    g.width = 300; g.height = 200; g.divisions = 8;
    g.voltsPerRow = 0.01; g.secondsPerColumn = 1e-6;
    int rows = 0, columns = 0;
    s.tolerance = ScopeQcSettings::Tolerance::Divisions; s.divisionV = 1; s.divisionH = 2; // 0.2 div, 0.2 div.
    TEST_ASSERT_TRUE(maskTolerance(s, g, 80, rows, columns));
    TEST_ASSERT_EQUAL_INT(5, rows);    // 25 rows a division.
    TEST_ASSERT_EQUAL_INT(6, columns); // 30 columns a division.
    s.tolerance = ScopeQcSettings::Tolerance::Percent; s.percentV = 3; s.percentH = 1; // 10 %, 1 %.
    TEST_ASSERT_TRUE(maskTolerance(s, g, 80, rows, columns));
    TEST_ASSERT_EQUAL_INT(8, rows);
    TEST_ASSERT_EQUAL_INT(3, columns);
    s.tolerance = ScopeQcSettings::Tolerance::Values; s.millivolts = 50; s.nanoseconds = 5000;
    TEST_ASSERT_TRUE(maskTolerance(s, g, 80, rows, columns));
    TEST_ASSERT_EQUAL_INT(5, rows);
    TEST_ASSERT_EQUAL_INT(5, columns);
    g.voltsPerRow = 0; // Uncalibrated: no values.
    TEST_ASSERT_FALSE(maskTolerance(s, g, 80, rows, columns));
    TEST_ASSERT_EQUAL_UINT32(10, ScopeQcSettings::step125(5, 1, 1, 50000));
    TEST_ASSERT_EQUAL_UINT32(20, ScopeQcSettings::step125(10, 1, 1, 50000));
    TEST_ASSERT_EQUAL_UINT32(50, ScopeQcSettings::step125(100, -1, 1, 50000));
    TEST_ASSERT_EQUAL_UINT32(1, ScopeQcSettings::step125(1, -1, 1, 50000));
    TEST_ASSERT_EQUAL_UINT32(0, ScopeQcSettings::step125(1, -1, 0, 1000000000));
    TEST_ASSERT_EQUAL_UINT32(1, ScopeQcSettings::step125(0, 1, 0, 1000000000));
    TEST_ASSERT_EQUAL_UINT32(5, ScopeQcSettings::step125(7, -1, 1, 50000));
    TEST_ASSERT_EQUAL_UINT32(50000, ScopeQcSettings::step125(50000, 1, 1, 50000));
    // All (as Settings > V/div steps: All): 25 and 40 too, 2.5 only where it is a whole unit.
    TEST_ASSERT_EQUAL_UINT32(25, ScopeQcSettings::step125(20, 1, 1, 50000, true));
    TEST_ASSERT_EQUAL_UINT32(40, ScopeQcSettings::step125(25, 1, 1, 50000, true));
    TEST_ASSERT_EQUAL_UINT32(50, ScopeQcSettings::step125(40, 1, 1, 50000, true));
    TEST_ASSERT_EQUAL_UINT32(4, ScopeQcSettings::step125(2, 1, 1, 50000, true));   // No 2.5 mV.
    TEST_ASSERT_EQUAL_UINT32(2500, ScopeQcSettings::step125(4000, -1, 1, 50000, true));
    TEST_ASSERT_EQUAL_UINT32(50, ScopeQcSettings::step125(20, 1, 1, 50000, false));
    TEST_ASSERT_TRUE(ScopeQcSettings{}.valid());
}
void test_csv_reference() {
    static CsvReference csv;
    static Trace trace;
    MaskGeometry g;
    g.width = 300; g.height = 200; g.divisions = 8;
    g.secondsPerColumn = 1e-3; g.voltsPerRow = 0.01; g.triggerX = 150; g.zeroRow = 100;
    csv.begin(0, g);
    const char *head[] = {"# OpenOSC CSV 1", "# timestamp_us=1,sequence=2,samples=1000,ring=1000,origin=0",
                          "# sample_rate=1000/1,timing_verified=1,layout=0,triggered=1,trigger_index=500",
                          "index,time_seconds,ch1_code,ch2_code,ch1_volts,ch2_volts"};
    for (const char *h : head) csv.feedLine(h, std::strlen(h));
    for (int i = 0; i < 1000; ++i) { // 1 kS/s, 1 ms a column: one sample a column, 0.5 V before the trigger, 1 V after.
        char line[96];
        const int n = std::snprintf(line, sizeof line, "%d,%g,0,0,%s,", i, i / 1000.0, i < 500 ? "0.5" : "1");
        csv.feedLine(line, size_t(n));
    }
    TEST_ASSERT_TRUE(csv.finish(trace));
    TEST_ASSERT_TRUE(trace.enabled);
    TEST_ASSERT_EQUAL_INT(50, trace.columns[100].a);  // 0.5 V: 50 rows above row 100.
    TEST_ASSERT_EQUAL_INT(0, trace.columns[200].a);   // 1 V.
    TEST_ASSERT_EQUAL_INT(0, trace.columns[299].a);
    TEST_ASSERT_EQUAL_INT(50, trace.columns[0].a);    // -150 ms: index 350.
    csv.begin(1, g); // CH2 has no volts here.
    for (const char *h : head) csv.feedLine(h, std::strlen(h));
    csv.feedLine("1,0.001,0,0,0.5,", 16);
    TEST_ASSERT_FALSE(csv.finish(trace));
    TEST_ASSERT_EQUAL_INT(int(CsvReference::Issue::NoVolts), int(csv.issue()));
    csv.begin(0, g); // Not ours.
    csv.feedLine("time,value", 10);
    TEST_ASSERT_FALSE(csv.finish(trace));
    TEST_ASSERT_EQUAL_INT(int(CsvReference::Issue::NotScopeCsv), int(csv.issue()));
}
// The margin: rows from the trace to the band's nearest edge where it came closest, 0 when outside.
void test_margin() {
    static MaskTest mask;
    TEST_ASSERT_TRUE(mask.build(flat(100), 0, 300, 5, 0));    // Band 95..105.
    TEST_ASSERT_EQUAL_INT(5, mask.check(flat(100), 0, 300).margin);
    TEST_ASSERT_EQUAL_INT(2, mask.check(flat(103), 0, 300).margin);
    Trace near = flat(100);
    near.columns[40].a = 96;                                   // One column 1 row from the top edge.
    TEST_ASSERT_EQUAL_INT(1, mask.check(near, 0, 300).margin);
    Trace out = flat(100);
    out.columns[40].a = 80;
    TEST_ASSERT_EQUAL_INT(0, mask.check(out, 0, 300).margin);
}
// The periodic check's settings: intervals, No signal and Stop after are part of valid().
void test_periodic_settings() {
    ScopeQcSettings s;
    TEST_ASSERT_TRUE(s.valid());
    TEST_ASSERT_EQUAL_UINT32(0, s.everyMs());
    s.every = 4;
    TEST_ASSERT_EQUAL_UINT32(10000, s.everyMs());
    s.every = ScopeQcSettings::EveryCount - 1;
    TEST_ASSERT_EQUAL_UINT32(600000, s.everyMs());
    TEST_ASSERT_TRUE(s.valid());
    s.every = ScopeQcSettings::EveryCount;
    TEST_ASSERT_FALSE(s.valid());
    s.every = 0;
    s.stopAfter = ScopeQcSettings::StopCount;
    TEST_ASSERT_FALSE(s.valid());
    s.stopAfter = 0;
    s.noSignal = ScopeQcSettings::NoSignal(3);
    TEST_ASSERT_FALSE(s.valid());
    s.noSignal = ScopeQcSettings::NoSignal::Off;
    s.every = 11;                         // Every 10 min: End after 10 min (one check) and saves 5 min apart are pointless.
    s.stopAfter = 4; s.saveGap = 3;       // 10 min
    TEST_ASSERT_FALSE(s.stopAllowed(4));
    TEST_ASSERT_TRUE(s.stopAllowed(6));   // 30 min: three checks (two intervals are 20 min).
    TEST_ASSERT_TRUE(s.stopAllowed(7));   // 1 h: six checks.
    TEST_ASSERT_TRUE(s.stopAllowed(13));  // 10 checks: always.
    TEST_ASSERT_TRUE(s.stopAllowed(15));  // 100 checks: always.
    TEST_ASSERT_FALSE(s.gapAllowed(3));
    TEST_ASSERT_TRUE(s.gapAllowed(0));
    TEST_ASSERT_EQUAL_UINT32(0, s.stopSeconds());
    s.normalize();
    TEST_ASSERT_EQUAL_UINT8(0, s.stopAfter);
    TEST_ASSERT_EQUAL_UINT8(0, s.saveGap);
    s.every = 8;                          // Every 60 s: 1 min is one check, 2 min the shortest offered.
    TEST_ASSERT_FALSE(s.stopAllowed(1));
    TEST_ASSERT_TRUE(s.stopAllowed(2));
    s.every = 0;
    for (unsigned k = 0; k < ScopeQcSettings::StopCount; ++k) TEST_ASSERT_TRUE(s.stopAllowed(k)); // Each capture: every choice.
    // Kept by value: each choice found again from its time or count; one not in the list is never.
    for (unsigned k = 1; k < ScopeQcSettings::StopCount; ++k)
        TEST_ASSERT_EQUAL_UINT8(k, ScopeQcSettings::stopIndex(ScopeQcSettings::StopSeconds[k], ScopeQcSettings::StopChecks[k]));
    TEST_ASSERT_EQUAL_UINT8(0, ScopeQcSettings::stopIndex(0, 0));
    TEST_ASSERT_EQUAL_UINT8(0, ScopeQcSettings::stopIndex(1234, 0));
    TEST_ASSERT_EQUAL_UINT8(2, ScopeQcSettings::stopIndex(120, 0));
    TEST_ASSERT_EQUAL_UINT8(16, ScopeQcSettings::stopIndex(0, 500));
    for (unsigned k = 0; k < ScopeQcSettings::StopCount; ++k) // One of time or checks, never both.
        TEST_ASSERT_FALSE(ScopeQcSettings::StopSeconds[k] && ScopeQcSettings::StopChecks[k]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_margin);
    RUN_TEST(test_periodic_settings);
    RUN_TEST(test_band_and_check);
    RUN_TEST(test_horizontal_tolerance_and_gaps);
    RUN_TEST(test_tolerances);
    RUN_TEST(test_csv_reference);
    return UNITY_END();
}
