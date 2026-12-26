#pragma once
#include "openosc/ui/scope/column_map.hpp"
#include "openosc/ui/scope/row_map.hpp"
#include <algorithm>

namespace openosc::plot {
// `at`, `rows`: where each column and its rows go on show (Model::columnMap, Model::rowMap).
template <class Path>
void traceGeometry(const Trace &trace, unsigned width, Style style, bool center, const ColumnMap &at, const RowMap &rows,
                   Path &path, Path &extrema) {
    int previous = Missing;
    for (unsigned column = 0; column < width; ++column) {
        const auto &p = trace.columns[column];
        const int x = at(column);
        if (p.first == Missing) {
            path.gap();
            previous = Missing;
            continue;
        }
        const int a = rows(p.a), b = rows(p.b), last = rows(p.last);
        if (style == Style::Points) {
            path.vertex(x, last);
            path.vertex(x, last + 1);
            path.gap();
        } else if (center) {
            path.vertex(x, (a + b) / 2);
        } else {
            const int lo = std::min(a, b), hi = std::max(a, b);
            if (style == Style::Envelope) {
                path.vertex(x, lo);
                path.vertex(x, hi + 1);
                path.gap();
            } else {
                path.vertex(x, last);
                const int before = previous == Missing ? rows(p.first) : previous;
                if (lo < std::min(before, last) || hi > std::max(before, last)) {
                    extrema.vertex(x, lo);
                    extrema.vertex(x, hi + 1);
                    extrema.gap();
                }
                previous = last;
            }
        }
    }
}

template <class Path>
void xyGeometry(const Point *points, unsigned count, Style style, Path &path) {
    for (unsigned i = 0; i < count; ++i) {
        const auto p = points[i];
        if (p.x == Missing || p.y == Missing) {
            path.gap();
            continue;
        }
        path.vertex(p.x, p.y);
        if (style == Style::Points) {
            path.vertex(p.x, p.y + 1);
            path.gap();
        }
    }
}
} // namespace openosc::plot
