// QC check statistics (dmm::QcStatistics): mean, sigma, min/max, Cp/Cpk against reference values, the last-N
// window, the histogram's bins and ends, and the edge cases (no part, one part, no spread, Min = Max).
#include "openosc/measurement/dmm/qc_statistics.hpp"
#include <unity.h>
#include <cmath>
#include <vector>

using namespace openosc::dmm;
void setUp() {}
void tearDown() {}
namespace {
QcStatistics fed(double lower, double upper, const std::vector<double> &values) {
    QcStatistics s;
    s.reset(lower, upper);
    for (const double v : values) s.add(v, v >= lower && v <= upper);
    return s;
}
} // namespace

void test_mean_sigma_and_capability() {
    // 1 kOhm +-5 %: 950 .. 1050. Values 990, 1000, 1010, 1000: mean 1000, sigma sqrt(200/3) = 8.165.
    const auto s = fed(950, 1050, {990, 1000, 1010, 1000});
    const auto m = s.summary();
    TEST_ASSERT_EQUAL_UINT32(4, m.count);
    TEST_ASSERT_EQUAL_UINT32(4, m.passes);
    TEST_ASSERT_DOUBLE_WITHIN(1e-9, 1000, m.mean);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, std::sqrt(200.0 / 3), m.sigma);
    TEST_ASSERT_EQUAL_DOUBLE(990, m.minimum);
    TEST_ASSERT_EQUAL_DOUBLE(1010, m.maximum);
    TEST_ASSERT_TRUE(m.capable);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 100 / (6 * std::sqrt(200.0 / 3)), m.cp);  // 2.041
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 50 / (3 * std::sqrt(200.0 / 3)), m.cpk);  // Centred: Cpk = Cp.
    TEST_ASSERT_EQUAL_INT(int(QcStatistics::Capability::Capable), int(m.capability()));
}
void test_off_centre_batch_lowers_cpk() {
    // Mean 1040 with the same spread: Cpk = (1050 - 1040) / 3 sigma.
    const auto m = fed(950, 1050, {1030, 1040, 1050, 1040}).summary();
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 10 / (3 * std::sqrt(200.0 / 3)), m.cpk);
    TEST_ASSERT_EQUAL_INT(int(QcStatistics::Capability::Poor), int(m.capability())); // 0.41
    const auto out = fed(950, 1050, {1060, 1070, 1080}).summary(); // Mean beyond the limit: a negative Cpk.
    TEST_ASSERT_TRUE(out.cpk < 0);
    TEST_ASSERT_EQUAL_UINT32(3, out.fails);
}
void test_large_values_keep_precision() {
    // 10 MOhm parts 1 ohm apart: sums of squares of 1e7 would lose the spread, Welford keeps it.
    std::vector<double> v;
    for (int i = 0; i < 1000; ++i) v.push_back(1e7 + (i % 2 ? 1 : -1));
    const auto m = fed(9.9e6, 10.1e6, v).summary();
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1e7, m.mean);
    TEST_ASSERT_DOUBLE_WITHIN(1e-3, std::sqrt(1000.0 / 999), m.sigma);
}
void test_last_parts_window() {
    QcStatistics s;
    s.reset(0, 10);
    for (int i = 0; i < 300; ++i) s.add(i < 250 ? 2.0 : 8.0, true); // The last 50 parts moved up.
    const auto all = s.summary(0), last = s.summary(50), ring = s.summary(200), more = s.summary(500);
    TEST_ASSERT_EQUAL_UINT32(300, all.count);
    TEST_ASSERT_EQUAL_UINT32(50, last.count);
    TEST_ASSERT_DOUBLE_WITHIN(1e-5, 8, last.mean);
    TEST_ASSERT_EQUAL_DOUBLE(0, last.sigma);
    TEST_ASSERT_FALSE(last.capable); // No spread.
    TEST_ASSERT_EQUAL_UINT32(200, ring.count);
    TEST_ASSERT_DOUBLE_WITHIN(1e-5, (150 * 2.0 + 50 * 8.0) / 200, ring.mean);
    TEST_ASSERT_EQUAL_UINT32(300, more.count); // A window past every part: all of them.
    QcStatistics few;
    few.reset(0, 10);
    few.add(3, true); few.add(5, false);
    const auto w = few.summary(25); // A window larger than the parts: all of them.
    TEST_ASSERT_EQUAL_UINT32(2, w.count);
    TEST_ASSERT_EQUAL_UINT32(1, w.fails);
    const auto newest = few.summary(1); // The last one only: the FAIL.
    TEST_ASSERT_EQUAL_UINT32(1, newest.count);
    TEST_ASSERT_EQUAL_UINT32(1, newest.fails);
    TEST_ASSERT_EQUAL_DOUBLE(5, newest.mean);
}
void test_histogram_bins_and_ends() {
    QcStatistics s;
    s.reset(100, 200); // 16 bins of 6.25 inside, 4 each side: 25 .. 275.
    int beyond = 0;
    TEST_ASSERT_EQUAL_UINT(QcStatistics::InsideFirst, s.bin(100, true, beyond));
    TEST_ASSERT_EQUAL_INT(0, beyond);
    TEST_ASSERT_EQUAL_UINT(QcStatistics::InsideLast, s.bin(199.9, true, beyond));
    TEST_ASSERT_EQUAL_UINT(QcStatistics::InsideLast, s.bin(200, true, beyond)); // On the limit: a PASS, inside.
    TEST_ASSERT_EQUAL_INT(0, beyond);
    TEST_ASSERT_EQUAL_UINT(QcStatistics::InsideLast + 1, s.bin(200.1, false, beyond));
    TEST_ASSERT_EQUAL_UINT(QcStatistics::InsideFirst - 1, s.bin(99.9999999, false, beyond));
    TEST_ASSERT_EQUAL_UINT(0, s.bin(10, false, beyond));
    TEST_ASSERT_EQUAL_INT(-1, beyond);
    TEST_ASSERT_EQUAL_UINT(QcStatistics::Bins - 1, s.bin(1000, false, beyond));
    TEST_ASSERT_EQUAL_INT(1, beyond);
    s.add(150, true); s.add(150.1, true); s.add(5, false);
    const auto m = s.summary();
    TEST_ASSERT_EQUAL_UINT32(2, m.bins[12]);
    TEST_ASSERT_EQUAL_UINT32(1, m.bins[0]);
    TEST_ASSERT_TRUE(m.below);
    TEST_ASSERT_FALSE(m.above);
}
void test_histogram_agrees_with_the_verdicts() {
    // Values on both limits and just past them, over all parts and over the window's rounded values.
    const double limits[][2] = {{4.9, 5.1}, {-0.1, 0.1}, {950, 1050}, {4.465e-9, 4.935e-9}, {9.9e6, 10.1e6}, {5, 5}};
    for (const auto &l : limits) {
        const double step = std::max((l[1] - l[0]) * 1e-9, std::fabs(l[1]) * 1e-9);
        const auto s = fed(l[0], l[1], {l[0] - step, l[0], l[1], l[1] + step, l[0], l[1]});
        for (const unsigned window : {0U, 5U}) {
            const auto m = s.summary(window);
            uint32_t inside = 0, outside = 0;
            for (unsigned i = 0; i < QcStatistics::Bins; ++i)
                (i >= QcStatistics::InsideFirst && i <= QcStatistics::InsideLast ? inside : outside) += m.bins[i];
            TEST_ASSERT_EQUAL_UINT32(4, m.passes);
            TEST_ASSERT_EQUAL_UINT32(m.passes, inside);
            TEST_ASSERT_EQUAL_UINT32(m.fails, outside);
        }
    }
}
void test_edge_cases() {
    QcStatistics s;
    s.reset(1, 2);
    auto m = s.summary();
    TEST_ASSERT_EQUAL_UINT32(0, m.count);
    TEST_ASSERT_FALSE(m.capable);
    s.add(1.5, true);
    m = s.summary();
    TEST_ASSERT_EQUAL_UINT32(1, m.count);
    TEST_ASSERT_EQUAL_DOUBLE(0, m.sigma);
    TEST_ASSERT_FALSE(m.capable); // One part: no spread known.
    s.add(NAN, false);
    TEST_ASSERT_EQUAL_UINT32(1, s.count()); // Not a value: not a part.
    QcStatistics same; // Min = Max: no tolerance, no capability, a histogram all the same.
    same.reset(5, 5);
    same.add(5, true); same.add(5.01, false);
    m = same.summary();
    TEST_ASSERT_FALSE(m.capable);
    TEST_ASSERT_TRUE(same.limits(5, 5));
    QcStatistics swapped;
    swapped.reset(2, 1);
    TEST_ASSERT_TRUE(swapped.limits(1, 2));
}
void test_verdicts() {
    using V = QcStatistics::Verdict;
    const auto verdict = [](const std::vector<double> &v) { return int(fed(950, 1050, v).summary().verdict()); };
    TEST_ASSERT_EQUAL_INT(int(V::Good), verdict({990, 1000, 1010, 1000}));      // Cp = Cpk = 2.04.
    TEST_ASSERT_EQUAL_INT(int(V::NearUpper), verdict({1015, 1025, 1035, 1025})); // Cp 2.04, Cpk 1.02.
    TEST_ASSERT_EQUAL_INT(int(V::NearLower), verdict({965, 975, 985, 975}));
    TEST_ASSERT_EQUAL_INT(int(V::FailUpper), verdict({1030, 1040, 1050, 1040})); // Cpk 0.41.
    TEST_ASSERT_EQUAL_INT(int(V::FailLower), verdict({950, 960, 970, 960}));
    TEST_ASSERT_EQUAL_INT(int(V::Tight), verdict({980, 1000, 1020, 1000}));      // Cp = Cpk = 1.02.
    TEST_ASSERT_EQUAL_INT(int(V::Wide), verdict({940, 1000, 1060, 1000}));       // Cp 0.68.
    TEST_ASSERT_EQUAL_INT(int(V::None), verdict({1000}));
    QcStatistics::Summary s;
    s.capable = true; s.lower = 950; s.upper = 1050;
    s.cp = 1.2; s.cpk = 1.1; s.mean = 1005;
    TEST_ASSERT_EQUAL_INT(int(V::Tight), int(s.verdict()));
    s.cpk = 0.8; s.mean = 1030;
    TEST_ASSERT_EQUAL_INT(int(V::TightOff), int(s.verdict()));
    TEST_ASSERT_EQUAL_INT(int(QcStatistics::Capability::Marginal), int(s.cpCapability()));
    TEST_ASSERT_EQUAL_INT(int(QcStatistics::Capability::Poor), int(s.capability()));
}
int main() {
    UNITY_BEGIN();
    RUN_TEST(test_mean_sigma_and_capability);
    RUN_TEST(test_off_centre_batch_lowers_cpk);
    RUN_TEST(test_large_values_keep_precision);
    RUN_TEST(test_last_parts_window);
    RUN_TEST(test_histogram_bins_and_ends);
    RUN_TEST(test_histogram_agrees_with_the_verdicts);
    RUN_TEST(test_edge_cases);
    RUN_TEST(test_verdicts);
    return UNITY_END();
}
