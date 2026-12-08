#include "ACSPL.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using Status = ACSPL::Status;
std::uint64_t now;

std::uint64_t STEE_ClockNS() { return now; }

void STEE_Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::string STEE_Fixture(const std::filesystem::path& directory, const char* name, const char* text) {
    const auto path = directory / name;
    std::ofstream file(path);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file << text;
    file.close();
    return path.u8string();
}

void STEE_TestFlow(const std::filesystem::path& directory) {
    ACSPL project;
    project.initialize(128, STEE_ClockNS);
    project.addBuffer(0, STEE_Fixture(directory, "vendor-flow.prg", R"(
INT repeats = 2, traversed, score
INT CONST expected = 5
LOOP repeats + 0.6
    LOOP 1.5
        traversed = traversed + 1
    END
    repeats = 0
END
LOOP -2
    traversed = 100
END
SWITCH traversed
CASE expected:
    score = 100
END
CASE expected + 1:
    score = 10
DEFAULT:
    score = score + 1
END
END
TILL 0, 3
STOP
)"));
    project.startBuffer(0);
    for (int tick = 0; tick < 100 && !project.isTimedWaiting(0); ++tick) project.RT(0);
    STEE_Require(project.isTimedWaiting(0), "TILL did not start its timeout");
    STEE_Require(project.getVariableValue(0, "traversed") == 6, "LOOP repetition count or rounding");
    STEE_Require(project.getVariableValue(0, "score") == 11, "SWITCH selection or fall-through");
    now = 2999999;
    STEE_Require(project.RT(0).status == Status::running && project.isWaiting(0), "TILL expired early");
    now = 3000000;
    STEE_Require(project.RT(0).status == Status::running && !project.isWaiting(0), "TILL failed to expire");
    STEE_Require(project.RT(0).status == Status::compiled, "execution did not reach STOP");
}

void STEE_TestAutoroutine(const std::filesystem::path& directory) {
    now = 0;
    ACSPL project;
    project.initialize(128, STEE_ClockNS);
    project.addBuffer(0, STEE_Fixture(directory, "vendor-autoroutine.prg", R"(
INT signal, total, mainPasses
CALL main_work
STOP
main_work:
WAIT 10; mainPasses = mainPasses + 1
RET
ON signal
CALL event_work
INTERRUPT
RET
event_work:
total = total + 1
RET
)"));
    project.compileBuffer(0);
    STEE_Require(project.RT(0).status == Status::compiled, "idle buffer ran before ON condition");

    const auto run_event = [&](Status resumed) {
        STEE_Require(project.RT(0).status == Status::running, "ON did not execute CALL");
        STEE_Require((project.getProgramState(0) & 0x80u) != 0, "PST #AUTO is not set");
        project.RT(0);
        project.RT(0);
        STEE_Require(project.RT(0).interrupts == 1, "ON body did not emit its interrupt");
        STEE_Require(project.RT(0).status == resumed, "ON RET did not restore interrupted state");
        STEE_Require((project.getProgramState(0) & 0x80u) == 0, "PST #AUTO remained set after RET");
    };
    project.setVariableValue(0, "signal", 1);
    run_event(Status::compiled);
    STEE_Require(project.RT(0).status == Status::compiled && project.getVariableValue(0, "total") == 1,
            "steady ON condition retriggered");
    project.setVariableValue(0, "signal", 0);
    project.startBuffer(0);
    project.RT(0);
    project.RT(0);
    STEE_Require(project.isWaiting(0), "WAIT did not begin in its CALL");
    now = 1000000;
    project.setVariableValue(0, "signal", 1);
    run_event(Status::running);
    STEE_Require(project.isTimedWaiting(0), "ON lost the paused WAIT timer");
    now = 9999999;
    project.RT(0);
    STEE_Require(project.isWaiting(0), "ON shortened the paused WAIT timer");
    now = 10000000;
    project.RT(0);
    STEE_Require(!project.isWaiting(0) && project.getVariableValue(0, "mainPasses") == 1,
            "ON did not resume the correct command within the line");
    project.RT(0);
    STEE_Require(project.RT(0).status == Status::compiled && project.getVariableValue(0, "total") == 2,
            "ON lost the interrupted CALL return address or rising edge");

    project.addBuffer(1, STEE_Fixture(directory, "vendor-direct-on.prg", "ON 0\nRET\n"));
    project.startBuffer(1);
    STEE_Require(project.RT(1).status == Status::compiled && project.getFault(1).find("1117") != std::string::npos,
            "direct ON did not fault with error 1117");
}

void STEE_TestBufferCommands(const std::filesystem::path& directory) {
    ACSPL project;
    project.addBuffer(0, STEE_Fixture(directory, "vendor-buffer-control.prg", R"(
INT localValue
DISABLEON
START 1, work
PAUSE 1
RESUME 1
STOP 1
ENABLEON(1)
PAUSE 0; localValue = 10
START 2, 4
STOPALL; localValue = 20
)"));
    project.addBuffer(1, STEE_Fixture(directory, "vendor-buffer-target.prg", R"(
INT workCount, onCount, signal = 1
workCount = 100
work:
workCount = workCount + 1
TILL 0
STOP
ON signal
onCount = onCount + 1
RET
)"));
    project.addBuffer(2, STEE_Fixture(directory, "vendor-buffer-line.prg", R"(
INT workCount
workCount = 100
workCount = workCount + 1
TILL 0
STOP
)"));
    project.compileProject();
    project.startBuffer(0);
    project.RT(0); // DISABLEON
    STEE_Require(project.RT(1).status == Status::compiled, "DISABLEON did not stop activation in an idle buffer");
    project.RT(0); // START by label
    project.RT(1);
    STEE_Require(project.getVariableValue(1, "workCount") == 1, "START did not enter the other buffer at its label");
    project.RT(0); // PAUSE
    STEE_Require(project.RT(1).status == Status::suspended && !project.isWaiting(1), "script did not pause target buffer");
    project.RT(0); // RESUME
    STEE_Require(project.RT(1).status == Status::running && project.isWaiting(1), "script did not resume the target buffer");
    project.RT(0); // STOP
    STEE_Require(project.RT(1).status == Status::compiled, "script did not stop the target buffer");
    project.RT(0); // ENABLEON
    STEE_Require(project.RT(1).status == Status::running, "ENABLEON did not enable activation in target buffer");
    STEE_Require(project.RT(1).status == Status::compiled && project.getVariableValue(1, "onCount") == 1,
            "the re-enabled autoroutine did not complete");
    STEE_Require(project.RT(0).status == Status::suspended && project.getVariableValue(0, "localValue") == 0,
            "PAUSE in the current buffer did not suspend before the next statement");
    project.resumeBuffer(0);
    project.RT(0);
    STEE_Require(project.getVariableValue(0, "localValue") == 10, "RESUME did not restore the statement index");
    project.RT(0); // START by source line
    project.RT(2);
    STEE_Require(project.getVariableValue(2, "workCount") == 1, "START did not use the requested source line");
    STEE_Require(project.RT(0).status == Status::compiled && project.getStatus(2) == Status::compiled
            && project.getVariableValue(0, "localValue") == 10, "STOPALL did not terminate all buffers immediately");

    project.addBuffer(3, STEE_Fixture(directory, "vendor-start-simulation.prg", "START/s 2, 4\nSTOP\n"));
    project.startBuffer(3);
    project.RT(3);
    project.RT(2);
    STEE_Require(project.getVariableValue(2, "workCount") == 100, "START/s skipped initial ACSPL+ statements");

    project.addBuffer(4, STEE_Fixture(directory, "vendor-invalid-start.prg", "START 4, 1\nSTOP\n"));
    project.startBuffer(4);
    STEE_Require(project.RT(4).status == Status::compiled && project.getFault(4).find("different buffer") != std::string::npos,
            "START accepted the buffer that issued it");
}

void STEE_TestFastCall(const std::filesystem::path& directory) {
    ACSPL project;
    project.addBuffer(0, STEE_Fixture(directory, "vendor-fast-functions.prg", R"(
REAL output
INT result, changes, outer = 11
REAL FASTCALL calculate(INT a, REAL x);
INT FASTCALL rounder(REAL input);
VOID FASTCALL update(INT REF first, INT delta, INT REF second);
output = 1 + calculate(2.6, 4.2) + calculate(-1.6, 5.2); result = rounder(-3.6); update(changes, result, changes)
STOP
REAL FASTCALL calculate(INT n, REAL x){
    REAL outer = x + n
    IF n > 0
        outer = outer * 2
    ELSEIF n = -2
        outer = outer - 1
    ELSE
        outer = 100
    END
    RET outer
}
INT FASTCALL rounder(REAL x){
    IF x < 0 RET x END
    RET 0
}
VOID FASTCALL update(INT REF a, INT value, INT REF b){
    a = a + value
    b = a + b
    value = 50
    RET
}
)"));
    project.startBuffer(0);
    STEE_Require(project.RT(0).status == Status::running && project.getVariableValue(0, "result") == -4,
            "FASTCALL did not return before the first cycle ended");
    STEE_Require(project.getVariableValue(0, "output") > 17.59 && project.getVariableValue(0, "output") < 17.61,
            "FASTCALL local initialization, IF or value parameters were incorrect");
    STEE_Require(project.getVariableValue(0, "outer") == 11 && project.getVariableValue(0, "changes") == -8,
            "local shadowing or aliased REF parameters were incorrect");
    STEE_Require(project.RT(0).status == Status::compiled, "FASTCALL advanced the caller by more than one cycle");

    project.addBuffer(1, STEE_Fixture(directory, "vendor-fast-functions-missing-ret.prg", R"(
INT result
INT FASTCALL selectValue(INT input);
result = selectValue(1)
STOP
INT FASTCALL selectValue(INT input){
    IF input > 5 RET input END
}
)"));
    project.startBuffer(1);
    STEE_Require(project.RT(1).status == Status::compiled && project.getFault(1).find("1208") != std::string::npos,
            "FASTCALL path without RET did not fault");

    project.addBuffer(2, STEE_Fixture(directory, "vendor-fast-functions-invalid-ref.prg", R"(
VOID FASTCALL update(INT REF value);
update(4)
STOP
VOID FASTCALL update(INT REF value){
    RET
}
)"));
    bool rejected = false;
    try {
        project.compileBuffer(2);
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("REF requires") != std::string::npos;
    }
    STEE_Require(rejected, "FASTCALL REF accepted a literal argument");
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    try {
        STEE_TestFlow(argv[1]);
        STEE_TestAutoroutine(argv[1]);
        STEE_TestBufferCommands(argv[1]);
        STEE_TestFastCall(argv[1]);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
