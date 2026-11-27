#include "acspl.h"
#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>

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
        const double integer = std::trunc(v2);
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
        const double v0 = c->vars[4u];
        if (!std::isfinite(v0)) return numeric_fault(c, 7u);
        c->move.axis = 0u;
        c->move.target = v0;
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
