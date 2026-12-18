// 例程：按需编译（手册“按需编译”）。
// 验证：StartBuffer、DebugBuffer、StepBuffer、StartProject、DebugProject、StepProject
// 对尚未编译的 Buffer 先编译；按需编译失败时整批都不启动。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("on-demand compile", [] {
        // 每种启动入口都从 fresh 状态开始，确认未显式编译也能工作。
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_StartBuffer(0);
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "StartBuffer compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
                "StartBuffer should compile and run");
        }
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_DebugBuffer(0);
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "DebugBuffer compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
                "DebugBuffer should compile and run");
        }
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_StepBuffer(0);
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "StepBuffer compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
                "StepBuffer should compile and suspend before first line");
        }
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_StartProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "StartProject compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
                "StartProject should compile and run all");
        }
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_DebugProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "DebugProject compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::running,
                "DebugProject should compile and run all");
        }
        {
            ACSPL controller;
            controller.HRAPL_Initialize();
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_StepProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "StepProject compile fault");
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::suspended,
                "StepProject should compile and suspend");
        }

        // 按需编译失败：选中项都不启动，失败的 Buffer 记录编译故障。
        acspl_test::TempDir temp("ondemand");
        const auto bad = temp.path() / "bad.pro";
        acspl_test::write_text_file(bad, "INT value\nvalue = missing\nSTOP\n");
        ACSPL broken;
        broken.HRAPL_Initialize();
        broken.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        broken.HRAPL_AddBuffer(1, bad.u8string());
        broken.HRAPL_StartProject();
        acspl_test::expect(broken.HRAPL_GetStatus(0) == ACSPL::Status::not_compiled,
            "valid buffer must not start when another selected buffer fails to compile");
        acspl_test::expect(broken.HRAPL_GetStatus(1) == ACSPL::Status::not_compiled,
            "failing buffer should stay uncompiled");
        acspl_test::expect(acspl_test::contains(broken.HRAPL_GetFault(1), "unknown variable"),
            "failing buffer should record the compile fault");
        acspl_test::expect(broken.HRAPL_GetFault(0).empty(),
            "valid buffer should not record a fault");
    });
}
