#include "acspl.h"
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
extern "C" void acspl_axis_ptp(const double*, std::size_t, std::size_t, uint32_t) noexcept;




static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double)==8, "binary64 required");
[[maybe_unused]] static uint64_t wait_clock(const ACSPL_Context *c);

void ACSPL_Init(ACSPL_Context *c, ACSPL_Clock clock_ns, uint64_t budget_ns) {
    if (!c) return;
    *c = {};
    c->clock_ns = clock_ns;
    c->budget_ns = budget_ns;


    if (budget_ns && !clock_ns) {
        c->error = ACSPL_BAD_STATE;
        c->status = ACSPL_FAULT;
    }
}
[[maybe_unused]] static ACSPL_Status finish(ACSPL_Context *c) {
    c->command = 0;
    c->call_depth = 0;
    c->wait_start_ns = c->wait_duration_ns = 0;
    return ACSPL_DONE;
}
static ACSPL_Status advance(ACSPL_Context *c, uint32_t next) {
    c->pc = next;
    c->command = 0;
    if (next == 6u) {
        c->error = ACSPL_MISSING_STOP;
        return ACSPL_FAULT;
    }
    return ACSPL_RUNNING;
}
[[maybe_unused]] static ACSPL_Status numeric_fault(ACSPL_Context *c, uint32_t line) {
    c->source_line = line;
    c->error = ACSPL_NUMERIC;
    return ACSPL_FAULT;
}
[[maybe_unused]] static bool bit_word(double value, uint32_t& word) {
    const auto rounded = std::round(value);
    if (!std::isfinite(rounded) || rounded < -2147483648.0 || rounded > 2147483647.0) return false;
    word = static_cast<uint32_t>(static_cast<int32_t>(rounded));
    return true;
}
[[maybe_unused]] static double signed_word(uint32_t word) {
    return word >= 0x80000000u ? static_cast<double>(word) - 4294967296.0 : word;
}
[[maybe_unused]] static bool bit_position(double value, unsigned& position) {
    if (value < 0 || value > 31 || std::trunc(value) != value) return false;
    position = static_cast<unsigned>(value);
    return true;
}
[[maybe_unused]] static uint32_t shift_right(uint32_t word, unsigned count) {
    if (word < 0x80000000u) return word >> count;
    return ~((~word) >> count);
}
struct StringValue {
    unsigned char bytes[254]{};
    std::size_t size = 0;
};
[[maybe_unused]] static bool append_string(StringValue& value, const char* bytes, std::size_t count) {
    if (count > sizeof(value.bytes) - value.size) return false;
    std::memcpy(value.bytes + value.size, bytes, count);
    value.size += count;
    return true;
}
[[maybe_unused]] static bool append_string(StringValue& value, const double* bytes, std::size_t count) {
    for (std::size_t i = 0; i < count && bytes[i] != 0; ++i) {
        if (value.size == sizeof(value.bytes) || !(bytes[i] > 0 && bytes[i] <= 255)) return false;
        value.bytes[value.size++] = static_cast<unsigned char>(bytes[i]);
    }
    return true;
}
[[maybe_unused]] static bool equal_strings(const StringValue& left, const StringValue& right) {
    return left.size == right.size && std::memcmp(left.bytes, right.bytes, left.size) == 0;
}
[[maybe_unused]] static bool store_string(double* bytes, std::size_t count, const StringValue& value) {
    if (value.size > count) return false;
    for (std::size_t i = 0; i < count; ++i) bytes[i] = i < value.size ? value.bytes[i] : 0;
    return true;
}
[[maybe_unused]] static uint64_t wait_clock(const ACSPL_Context *c) {
    if (c->clock_ns) return c->clock_ns();
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}
[[maybe_unused]] static double current_time(ACSPL_Context *c) {
    if (!c->time_sampled) {
        c->time_ms = static_cast<double>(wait_clock(c) - c->epoch_ns) / 1000000.0;
        c->time_sampled = 1;
    }
    return c->time_ms;
}
static ACSPL_Status step(ACSPL_Context *c) {
    switch (c->pc) {
case 0u:
    c->source_line = 4u;
    if (c->command <= 0u) {
        const double v0 = c->vars[1u];
        if (!std::isfinite(v0)) return numeric_fault(c, 4u);
        const double v1 = 1.00000000000000000e+00;
        const double v2 = v0 + v1;
        if (!std::isfinite(v2)) return numeric_fault(c, 4u);
        const double integer = std::round(v2);
        if (integer < -2147483648.0 || integer > 2147483647.0) return numeric_fault(c, 4u);
        c->vars[1u] = integer;
    }
    if (c->command <= 1u) {
        const double v0 = c->vars[0u];
        if (!std::isfinite(v0)) return numeric_fault(c, 4u);
        if (!v0) { c->command = 1u; return ACSPL_WAITING; }
    }
    return advance(c, 1u);
case 1u:
    c->source_line = 5u;
    if (c->command <= 0u) {
        const double v0 = c->vars[2u];
        if (!std::isfinite(v0)) return numeric_fault(c, 5u);
        const double v1 = c->vars[3u];
        if (!std::isfinite(v1)) return numeric_fault(c, 5u);
        const double v2 = v0 * v1;
        if (!std::isfinite(v2)) return numeric_fault(c, 5u);
        const double v3 = 2.00000000000000000e+00;
        const double v4 = v2 + v3;
        if (!std::isfinite(v4)) return numeric_fault(c, 5u);
        c->vars[4u] = v4;
    }
    return advance(c, 2u);
case 2u:
    c->source_line = 6u;
    if (c->command <= 0u) {
        const double v0 = c->vars[4u];
        if (!std::isfinite(v0)) return numeric_fault(c, 6u);
        const double v1 = 0.00000000000000000e+00;
        const double v2 = v0 > v1;
        if (!std::isfinite(v2)) return numeric_fault(c, 6u);
        if (!v2) return advance(c, 5u);
    }
    return advance(c, 3u);
case 3u:
    c->source_line = 7u;
    if (c->command <= 0u) {
        const double axis_0_0 = 0.00000000000000000e+00;
        const double axis_1_0 = c->vars[4u];
        if (!std::isfinite(axis_1_0)) return numeric_fault(c, 7u);
        const double axis_values[] = {axis_0_0, axis_1_0};
        if (axis_0_0 < 0 || axis_0_0 > 63 || std::trunc(axis_0_0) != axis_0_0) return numeric_fault(c, 7u);
        acspl_axis_ptp(axis_values, 1u, 1u, 0u);
        c->move.axis = static_cast<uint32_t>(axis_values[0]);
        c->move.target = axis_values[1];
        c->move.relative = 0u;
        c->move.has_velocity = 0u;
        c->move.velocity = 0.0;
        ++c->move_count;
    }
    return advance(c, 4u);
case 4u:
    c->source_line = 8u;
    if (c->command <= 0u) {
    }
    return advance(c, 5u);
case 5u:
    c->source_line = 9u;
    if (c->command <= 0u) {
        return finish(c);
    }
    return advance(c, 6u);

    default:
        c->error = ACSPL_BAD_STATE;
        return ACSPL_FAULT;
    }
}
ACSPL_Status ACSPL_RT(ACSPL_Context *c) {
    if (!c) return ACSPL_FAULT;
    c->move_count = 0;
    c->interrupt_count = 0;
    c->time_sampled = 0;
    if (c->status == ACSPL_DONE || c->status == ACSPL_FAULT) return c->status;
    const uint64_t start = c->clock_ns ? c->clock_ns() : 0;
    c->status = step(c);
    if (c->clock_ns) {
        c->last_ns = c->clock_ns() - start;
        if (c->last_ns > c->peak_ns) c->peak_ns = c->last_ns;
        if (c->budget_ns && c->last_ns > c->budget_ns && c->status != ACSPL_FAULT) {
            c->error = ACSPL_OVERRUN;
            c->status = ACSPL_FAULT;
        }
    }
    if (c->status == ACSPL_FAULT) {
        c->move_count = 0;
        c->interrupt_count = 0;
    }
    return c->status;
}
