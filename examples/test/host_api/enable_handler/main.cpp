// 例程：单轴 ENABLE 宿主回调（手册“单轴 ENABLE 回调”）。
// 验证：绑定回调后单轴 ENABLE 同步调用回调并使用返回值判定成功；
// 回调失败时脚本记录运行故障；传 nullptr 恢复默认打印桥接。
#include "test_support.hpp"

namespace {
unsigned handler_calls = 0;
unsigned handler_last_axis = 0;
int handler_result = 0;

// 记录轴号并返回预设结果；返回 0 表示成功。
int Handler(std::uint32_t axis) noexcept
{
    ++handler_calls;
    handler_last_axis = axis;
    return handler_result;
}
} // namespace

int main()
{
    return acspl_test::run_case("single-axis ENABLE handler", [] {
        acspl::host::HRAPL_SetEnableHandler(Handler);

        // 成功路径：回调返回 0，脚本正常完成。
        handler_calls = 0;
        handler_result = 0;
        {
            ACSPL controller;
            acspl_test::SimClock::reset();
            controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "compile fault");
            controller.HRAPL_StartBuffer(0);
            acspl_test::run_until_stop(controller, 0, 10);
            acspl_test::expect(handler_calls == 1 && handler_last_axis == 0,
                "handler should be called once with axis 0");
            acspl_test::expect(controller.HRAPL_GetFault(0).empty(), "success path has no fault");
        }

        // 失败路径：回调返回非 0，脚本在执行 ENABLE 的周期锁存运行故障。
        handler_calls = 0;
        handler_result = 1;
        {
            ACSPL controller;
            acspl_test::SimClock::reset();
            controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
            controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
            controller.HRAPL_CompileProject();
            controller.HRAPL_StartBuffer(0);
            controller.RT();
            acspl_test::expect(handler_calls == 1, "failing handler should still be called");
            const auto fault = controller.HRAPL_GetFault(0);
            acspl_test::expect(acspl_test::contains(fault, "ENABLE failed"),
                "failing handler should create a fault: " + fault);
            acspl_test::expect(controller.HRAPL_GetStatus(0) == ACSPL::Status::compiled,
                "faulted buffer should stop");
        }

        // 解除绑定：恢复默认打印桥接，回调不再被调用。
        handler_result = 0;
        handler_calls = 0;
        acspl::host::HRAPL_SetEnableHandler(nullptr);
        {
            std::string output;
            {
                acspl_test::Capture capture;
                ACSPL controller;
                acspl_test::SimClock::reset();
                controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
                controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
                controller.HRAPL_CompileProject();
                controller.HRAPL_StartBuffer(0);
                acspl_test::run_until_stop(controller, 0, 10);
                output = capture.finish();
            }
            acspl_test::expect(handler_calls == 0, "default bridge should not call the handler");
            acspl_test::expect(acspl_test::contains(output, "ACSPL ENABLE 目标轴=[0]"),
                "default bridge output: " + output);
        }
        acspl::host::HRAPL_SetEnableHandler(nullptr);
    });
}
