// 例程：运行故障隔离（手册“周期状态、故障和变量”）。
// 验证：某个 Buffer 的运行故障只停止出错者，其他 Buffer 继续调度。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("runtime fault isolation", [] {
        acspl_test::TempDir temp("fault");
        const auto bad = temp.path() / "bad.pro";
        acspl_test::write_text_file(bad, "INT zero\nREAL value\nvalue = 1 / zero\nSTOP\n");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, bad.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u})
            acspl_test::expect(controller.HRAPL_GetFault(id).empty(), "compile fault");
        controller.HRAPL_StartProject();
        bool saw_fault = false;
        for (int i = 0; i < 5; ++i) {
            acspl_test::SimClock::advance_ms(1);
            const auto& statuses = controller.RT();
            if (!saw_fault) {
                const auto fault = controller.HRAPL_GetFault(1);
                if (!fault.empty()) {
                    acspl_test::expect(acspl_test::contains(fault, "line 3:")
                            && acspl_test::contains(fault, "division by zero"),
                        "bad buffer fault: " + fault);
                    acspl_test::expect(statuses.at(1) == ACSPL::Status::compiled,
                        "faulted buffer should be stopped");
                    saw_fault = true;
                }
            }
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(),
                "good buffer must not inherit the runtime fault");
            acspl_test::expect(statuses.at(0) == ACSPL::Status::running,
                "good buffer should keep running");
        }
        acspl_test::expect(saw_fault, "bad buffer should fault during the run");
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::compiled,
            "faulted buffer remains stopped");
        controller.HRAPL_StopProject();
    });
}
