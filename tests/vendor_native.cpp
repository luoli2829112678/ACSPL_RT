#include "acspl.h"

#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
std::uint64_t now_ns = 0;
std::uint64_t STEE_ClockNS() { return now_ns; }

void STEE_Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
}

int main() {
    try {
        ACSPL_Context context;
        ACSPL_Init(&context, STEE_ClockNS, 0);
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING && context.vars[ACSPL_VAR_COUNT] == 2,
            "first LOOP iteration did not run with the initial COPY");
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING && context.vars[ACSPL_VAR_COUNT] == 5
            && context.vars[ACSPL_VAR_MODE] == 1, "BLOCK did not resume the remaining instructions");
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING && context.vars[ACSPL_VAR_RESULT] == 8
            && context.vars[ACSPL_VAR_ALIASVALUE] == 6,
            "FASTCALL return value or aliased REF did not complete in the same cycle");
        STEE_Require(ACSPL_RT(&context) == ACSPL_WAITING, "TILL did not wait");
        context.vars[ACSPL_VAR_FLAG] = 1;
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING && context.vars[ACSPL_VAR_MODE] == 11,
            "ON did not interrupt TILL");
        STEE_Require(ACSPL_RT(&context) == ACSPL_WAITING, "RET did not restore TILL");
        now_ns = 2000000;
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING, "TILL timeout did not advance");
        STEE_Require(ACSPL_RT(&context) == ACSPL_RUNNING && context.move_count == 1
            && context.move.axis == 2 && context.move.target == 8 && context.move.relative
            && context.move.has_velocity && context.move.velocity == 20, "PTP arguments were not delivered");
        STEE_Require(ACSPL_RT(&context) == ACSPL_DONE, "STOP did not end the program");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
