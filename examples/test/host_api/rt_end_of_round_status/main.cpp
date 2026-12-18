// 例程：RT 整轮结束状态（手册“周期状态、故障和变量”）。
// 验证：1 号 Buffer 在同一 RT 后执行的 PAUSE 0 会挂起先执行的 0 号 Buffer，
// 状态表返回整轮结束时的最终状态。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("end-of-round status", [] {
        acspl_test::TempDir temp("round");
        const auto pause = temp.path() / "pause.pro";
        acspl_test::write_text_file(pause, "PAUSE 0\nSTOP\n");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, pause.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u})
            acspl_test::expect(controller.HRAPL_GetFault(id).empty(), "compile fault");
        controller.HRAPL_StartProject();
        const auto& statuses = controller.RT();
        acspl_test::expect(statuses.size() == 2, "status table should contain both buffers");
        acspl_test::expect(statuses.begin()->first == 0 && statuses.rbegin()->first == 1,
            "status table should be ordered by buffer id");
        acspl_test::expect(statuses.at(0) == ACSPL::Status::suspended,
            "buffer 0 should be suspended by buffer 1 in the same RT");
        acspl_test::expect(statuses.at(1) == ACSPL::Status::running,
            "buffer 1 should continue after PAUSE 0");
        controller.RT();
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
            "buffer 0 stays suspended");
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::compiled,
            "buffer 1 reaches STOP");
    });
}
