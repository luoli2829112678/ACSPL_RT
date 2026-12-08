#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace acspl::array_ops {

enum class Operation { average, copy, shift, fill, maximum, maximum_index, minimum, minimum_index, size };

struct Array {
    double* values;
    std::size_t rows;
    std::size_t columns;
    bool vector;
    bool integer;
};

struct Section {
    std::size_t row;
    std::size_t column;
    std::size_t rows;
    std::size_t columns;
};

inline bool HRAPL_Index(double value, std::size_t extent) noexcept {
    return value >= 0 && value < static_cast<double>(extent) && std::trunc(value) == value;
}

inline bool HRAPL_Interval(const double* arguments, std::size_t extent, std::size_t& begin,
                     std::size_t& length) noexcept {
    if (!HRAPL_Index(arguments[0], extent) || !HRAPL_Index(arguments[1], extent) || arguments[1] < arguments[0])
        return false;
    begin = static_cast<std::size_t>(arguments[0]);
    length = static_cast<std::size_t>(arguments[1]) - begin + 1;
    return true;
}

inline bool HRAPL_Section(const Array& array, const double* arguments, std::size_t count, Section& result) noexcept {
    result = {0, 0, array.rows, array.columns};
    if (!count) return true;
    if (array.vector) return count == 2 && HRAPL_Interval(arguments, array.columns, result.column, result.columns);
    if (!HRAPL_Interval(arguments, array.rows, result.row, result.rows)) return false;
    return count == 2 || HRAPL_Interval(arguments + 2, array.columns, result.column, result.columns);
}

inline double& HRAPL_Cell(const Array& array, const Section& area, std::size_t position) noexcept {
    const auto row = area.row + position / area.columns;
    const auto column = area.column + position % area.columns;
    return array.values[row * array.columns + column];
}

inline bool HRAPL_Convert(double& value, bool integer) noexcept {
    if (!std::isfinite(value)) return false;
    if (!integer) return true;
    value = std::round(value);
    return value >= -2147483648.0 && value <= 2147483647.0;
}

inline bool HRAPL_Evaluate(Operation operation, Array source, Array destination, const double* arguments,
                     std::size_t count, double* scratch, double& result) noexcept {
    result = 0;
    if (operation == Operation::size) {
        if (count && arguments[0] != 1 && arguments[0] != 2) return false;
        result = static_cast<double>(!count ? source.rows * source.columns
            : arguments[0] == 1 ? source.columns : source.rows);
        return true;
    }
    if (operation == Operation::shift) {
        if (!HRAPL_Index(arguments[1], source.columns) || !std::isfinite(source.values[0])) return false;
        result = source.values[0];
        std::move(source.values + 1, source.values + source.columns, source.values);
        source.values[static_cast<std::size_t>(arguments[1])] = arguments[0];
        return true;
    }
    if (operation == Operation::fill) {
        Section target{};
        auto value = arguments[0];
        if (!HRAPL_Section(source, arguments + 1, count - 1, target) || !HRAPL_Convert(value, source.integer)) return false;
        for (std::size_t i = 0; i < target.rows * target.columns; ++i)
            HRAPL_Cell(source, target, i) = value;
        return true;
    }

    Section input{};
    const auto range_count = operation == Operation::copy ? count / 2 : count;
    if (!HRAPL_Section(source, arguments, range_count, input)) return false;
    const auto elements = input.rows * input.columns;
    if (operation == Operation::copy) {
        Section target{};
        const auto* target_range = count ? arguments + range_count : nullptr;
        if (!HRAPL_Section(destination, target_range, range_count, target)
            || target.rows * target.columns < elements)
            return false;
        for (std::size_t i = 0; i < elements; ++i) {
            scratch[i] = HRAPL_Cell(source, input, i);
            if (!HRAPL_Convert(scratch[i], destination.integer)) return false;
        }
        for (std::size_t i = 0; i < elements; ++i) HRAPL_Cell(destination, target, i) = scratch[i];
        return true;
    }
    if (operation == Operation::average) {
        const auto scale = static_cast<double>(elements);
        for (std::size_t i = 0; i < elements; ++i) result += HRAPL_Cell(source, input, i) / scale;
        return std::isfinite(result);
    }
    const bool minimum = operation == Operation::minimum || operation == Operation::minimum_index;
    std::size_t best = 0;
    result = HRAPL_Cell(source, input, 0);
    if (!std::isfinite(result)) return false;
    for (std::size_t i = 1; i < elements; ++i) {
        const auto value = HRAPL_Cell(source, input, i);
        if (!std::isfinite(value)) return false;
        if (minimum ? value < result : value > result) {
            result = value;
            best = i;
        }
    }
    if (operation == Operation::minimum_index || operation == Operation::maximum_index)
        result = static_cast<double>(input.column + best % input.columns);
    return true;
}
} // namespace acspl::array_ops
