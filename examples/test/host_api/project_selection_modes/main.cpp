// 例程：Project 方法的选择范围（手册“单个、勾选多个和全部”）。
// 验证：编译、启动、暂停、恢复、停止和单步的选中列表与空列表行为；
// 重复/乱序编号只处理一次；运行中的整组单步请求被拒绝；未知编号抛出异常。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("project selection modes", [] {
        acspl_test::TempDir temp("selection");
        const auto slow = temp.path() / "slow.pro";
        const auto slow_source = std::string(
            "! 无限循环，便于观察运行与挂起状态。\n"
            "INT ticks\n"
            "WHILE ticks >= 0\n"
            "    ticks++\n"
            "END\n"
            "STOP\n");
        acspl_test::write_text_file(slow, slow_source);
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, slow.u8string());
        controller.HRAPL_AddBuffer(3, slow.u8string());

        // 勾选 1 和 3 编译：0 号保持未编译。
        controller.HRAPL_CompileProject({1, 3});
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "buffer 0 should stay uncompiled");
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::compiled
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::compiled,
            "selected buffers should compile");
        // 乱序、重复编号启动；只处理一次。
        controller.HRAPL_StartProject({3, 1, 1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::running,
            "selected buffers should run");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "unselected buffer should stay untouched");
        // 暂停一项，另一项继续运行。
        controller.HRAPL_PauseProject({1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::suspended,
            "buffer 1 should be suspended");
        acspl_test::expect(controller.HRAPL_GetStatus(3) == ACSPL::Status::running,
            "buffer 3 should keep running");
        controller.HRAPL_ResumeProject({1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running,
            "buffer 1 should resume");
        controller.HRAPL_StopProject({1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::compiled,
            "buffer 1 should stop");
        acspl_test::expect(controller.HRAPL_GetStatus(3) == ACSPL::Status::running,
            "buffer 3 should keep running after stopping buffer 1");

        // 省略参数 = 全部：未编译的 0 号按需编译并启动。
        controller.HRAPL_StartProject();
        acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "on-demand compile of buffer 0 should succeed");
        acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running
                && controller.HRAPL_GetStatus(1) == ACSPL::Status::running
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::running,
            "default project start should run all buffers");
        // 默认暂停全部。
        controller.HRAPL_PauseProject();
        for (unsigned id : {0u, 1u, 3u})
            acspl_test::expect(controller.HRAPL_GetStatus(id) == ACSPL::Status::suspended,
                "pause all should suspend every running buffer");
        // 空列表同样表示全部。
        controller.HRAPL_ResumeProject(ACSPL::BufferIds{});
        for (unsigned id : {0u, 1u, 3u})
            acspl_test::expect(controller.HRAPL_GetStatus(id) == ACSPL::Status::running,
                "empty selected list should resume all");
        controller.HRAPL_StopProject();
        for (unsigned id : {0u, 1u, 3u})
            acspl_test::expect(controller.HRAPL_GetStatus(id) == ACSPL::Status::compiled,
                "default project stop should stop all");

        // 运行中的 Buffer 会让整组单步请求抛出 std::logic_error，且不改变状态。
        controller.HRAPL_StartProject({3, 1, 1});
        acspl_test::expect_throws<std::logic_error>([&] {
            controller.HRAPL_StepProject({1});
        }, "step while running");
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::running,
            "rejected step should not change running buffers");
        // 乱序重复的暂停列表只处理一次；只恢复被勾选的项。
        controller.HRAPL_PauseProject({3, 1, 3});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::suspended
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::suspended,
            "pause selection should suspend both");
        controller.HRAPL_ResumeProject({1});
        acspl_test::expect(controller.HRAPL_GetStatus(1) == ACSPL::Status::running
                && controller.HRAPL_GetStatus(3) == ACSPL::Status::suspended,
            "resume selection should only resume buffer 1");
        controller.HRAPL_StopProject({3, 1});
        // 未知编号在批量控制前抛出 std::out_of_range。
        acspl_test::expect_throws<std::out_of_range>([&] {
            controller.HRAPL_PauseProject({99});
        }, "pause unknown buffer");
    });
}
