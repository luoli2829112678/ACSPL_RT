#include <algorithm>
#include <cmath>
#include <cstddef>

namespace acspl_matrix {

enum class Operation { copy, add, subtract, multiply, scale, elementwise, divide, identity, transpose, inverse };

struct Input {
    const double* values = nullptr;
    std::size_t rows = 0;
    std::size_t columns = 0;
};

struct Output {
    double* values;
    std::size_t rows;
    std::size_t columns;
};

inline void HRAPL_Identity(double* out, std::size_t order) {
    std::fill_n(out, order * order, 0.0);
    for (std::size_t i = 0; i < order; ++i) out[i * order + i] = 1.0;
}

inline bool HRAPL_Finite(const double* cells, std::size_t count) {
    return std::all_of(cells, cells + count, [](double value) { return std::isfinite(value); });
}

inline bool HRAPL_Invert(Input input, double* out, double* work) {
    const auto order = input.rows;
    const auto size = order * order;
    if (!HRAPL_Finite(input.values, size)) return false;
    std::copy_n(input.values, size, work);
    HRAPL_Identity(out, order);
    for (std::size_t column = 0; column < order; ++column) {
        auto pivot = column;
        for (std::size_t row = column + 1; row < order; ++row) {
            if (std::abs(work[row * order + column]) > std::abs(work[pivot * order + column]))
                pivot = row;
        }
        const auto divisor = work[pivot * order + column];
        if (divisor == 0 || !std::isfinite(divisor)) return false;
        if (pivot != column) {
            std::swap_ranges(work + pivot * order, work + (pivot + 1) * order, work + column * order);
            std::swap_ranges(out + pivot * order, out + (pivot + 1) * order, out + column * order);
        }
        auto* principal = work + column * order;
        auto* inverse_row = out + column * order;
        for (std::size_t i = 0; i < order; ++i) {
            principal[i] /= divisor;
            inverse_row[i] /= divisor;
        }
        for (std::size_t row = 0; row < order; ++row) {
            if (row == column) continue;
            auto* target = work + row * order;
            auto* inverse_target = out + row * order;
            const auto factor = target[column];
            for (std::size_t i = 0; i < order; ++i) {
                target[i] -= factor * principal[i];
                inverse_target[i] -= factor * inverse_row[i];
            }
        }
    }
    return HRAPL_Finite(work, size) && HRAPL_Finite(out, size);
}

inline void HRAPL_Multiply(Input left, Input right, double* out) {
    for (std::size_t row = 0; row < left.rows; ++row) {
        for (std::size_t column = 0; column < right.columns; ++column) {
            double sum = 0;
            for (std::size_t i = 0; i < left.columns; ++i)
                sum += left.values[row * left.columns + i] * right.values[i * right.columns + column];
            out[row * right.columns + column] = sum;
        }
    }
}

// Compilation validates shapes and reserves workspace for the result and any inversion.
inline bool HRAPL_Execute(Operation op, Input left, Input right, Output output, double scalar, double* work) {
    const auto count = output.rows * output.columns;
    switch (op) {
    case Operation::copy:
        std::copy_n(left.values, count, work);
        break;
    case Operation::add:
        for (std::size_t i = 0; i < count; ++i) work[i] = left.values[i] + right.values[i];
        break;
    case Operation::subtract:
        for (std::size_t i = 0; i < count; ++i) work[i] = left.values[i] - right.values[i];
        break;
    case Operation::multiply:
        HRAPL_Multiply(left, right, work);
        break;
    case Operation::scale:
        for (std::size_t i = 0; i < count; ++i) work[i] = left.values[i] * scalar;
        break;
    case Operation::elementwise:
        for (std::size_t i = 0; i < count; ++i) work[i] = left.values[i] * right.values[i];
        break;
    case Operation::divide: {
        auto* inverse = work + count;
        if (!HRAPL_Invert(right, inverse, inverse + right.rows * right.columns)) return false;
        HRAPL_Multiply(left, {inverse, right.rows, right.columns}, work);
        break;
    }
    case Operation::identity:
        HRAPL_Identity(work, output.rows);
        break;
    case Operation::transpose:
        for (std::size_t row = 0; row < left.rows; ++row)
            for (std::size_t column = 0; column < left.columns; ++column)
                work[column * output.columns + row] = left.values[row * left.columns + column];
        break;
    case Operation::inverse:
        if (!HRAPL_Invert(left, work, work + count)) return false;
        break;
    }
    if (!HRAPL_Finite(work, count)) return false;
    std::copy_n(work, count, output.values);
    return true;
}

} // namespace acspl_matrix
