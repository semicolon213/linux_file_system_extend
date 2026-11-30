#include "disk/disk.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace filescope::disk {
namespace {

constexpr auto kRemainder = std::numeric_limits<std::uint32_t>::max();

struct Cell {
    std::uint32_t node;
    long double weight;
};

std::uint64_t weight(const Report &report, std::uint32_t node) {
    const auto &size = report.nodes[node].size;
    return report.metric == Metric::LOGICAL ? size.logical : size.allocated;
}

double fraction(long double part, long double whole) { return static_cast<double>(part / whole); }

void layout_children(const Report &report, TreemapRect bounds, std::uint32_t max_depth,
                     double min_area, std::vector<TreemapRect> &rectangles) {
    std::vector<Cell> cells;
    long double remaining = 0;
    for (auto child : report.nodes[bounds.node].children) {
        if (child >= report.nodes.size() || child == bounds.node) {
            continue;
        }
        const auto size = static_cast<long double>(weight(report, child));
        if (size > 0) {
            cells.push_back({child, size});
            remaining += size;
        }
    }
    if (cells.empty()) {
        return;
    }
    const auto parent = static_cast<long double>(weight(report, bounds.node));
    if (parent > remaining) {
        cells.push_back({kRemainder, parent - remaining});
        remaining = parent;
    }
    std::stable_sort(cells.begin(), cells.end(),
                     [](Cell a, Cell b) { return a.weight > b.weight; });

    ++bounds.depth;
    for (std::size_t first = 0; first < cells.size();) {
        if (bounds.width <= 0 || bounds.height <= 0 || remaining <= 0) {
            break;
        }
        const bool vertical = bounds.width >= bounds.height;
        auto &long_side = vertical ? bounds.width : bounds.height;
        const auto short_side = vertical ? bounds.height : bounds.width;
        const auto scale = static_cast<long double>(long_side) / short_side / remaining;
        const auto largest = cells[first].weight;
        const auto worst_ratio = [scale, largest](long double row_weight, long double smallest) {
            const auto thickness = scale * row_weight;
            return std::max(thickness * row_weight / smallest, largest / (row_weight * thickness));
        };
        auto sum = largest;
        auto last = first + 1;
        while (last < cells.size()) {
            const auto next = cells[last].weight;
            if (worst_ratio(sum + next, next) > worst_ratio(sum, cells[last - 1].weight)) {
                break;
            }
            sum += next;
            ++last;
        }

        const auto thickness =
            last == cells.size() ? long_side : long_side * fraction(sum, remaining);
        double offset = 0;
        for (auto i = first; i < last; ++i) {
            const auto cell = cells[i];
            const auto length =
                i + 1 == last ? short_side - offset : short_side * fraction(cell.weight, sum);
            if (cell.node != kRemainder && thickness > 0 && length > 0 &&
                thickness * length >= min_area) {
                const TreemapRect rect{cell.node,
                                       bounds.depth,
                                       bounds.x + (vertical ? 0 : offset),
                                       bounds.y + (vertical ? offset : 0),
                                       vertical ? thickness : length,
                                       vertical ? length : thickness};
                rectangles.push_back(rect);
                if (rect.depth < max_depth) {
                    layout_children(report, rect, max_depth, min_area, rectangles);
                }
            }
            offset += length;
        }
        (vertical ? bounds.x : bounds.y) += thickness;
        long_side -= thickness;
        remaining -= sum;
        first = last;
    }
}

} // namespace

std::vector<TreemapRect> layout_treemap(const Report &report, std::uint32_t node, double x,
                                        double y, double width, double height, std::uint32_t depth,
                                        double min_area) {
    std::vector<TreemapRect> rectangles;
    if (node < report.nodes.size() && depth != 0 && width > 0 && height > 0 &&
        std::isfinite(x + width) && std::isfinite(y + height)) {
        layout_children(report, {node, 0, x, y, width, height}, std::min(depth, 256U), min_area,
                        rectangles);
    }
    return rectangles;
}

} // namespace filescope::disk
