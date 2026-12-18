// 例程：D-Buffer 公共声明区（手册 syntax-20）。
// 验证：普通 Buffer 使用 D-Buffer 的结构体、GLOBAL 实例和函数；
// 私有结构体实例 scratch 在 D-Buffer 函数内独立于 Buffer 自己的同名局部实例。
#include "test_support.hpp"

int main()
{
    return acspl_test::run_case("D-Buffer public declarations", [] {
        acspl_test::TempDir temp("dbuffer");
        const auto dbuf = temp.path() / "shared.dbuf";
        // 公共声明文件：定义 Counter 类型、私有实例 scratch、共享实例 sharedCounter 和函数 nextValue。
        acspl_test::write_text_file(dbuf, R"dbuf(! D-Buffer 公共声明区：类型、实例和函数。
STRUCT Counter {
    INT value
}
Counter scratch
GLOBAL Counter sharedCounter
INT nextValue() {
    scratch.value = scratch.value + 1
    RET scratch.value
}
STOP
)dbuf");
        const auto consumer = temp.path() / "consumer.pro";
        // 第二个 Buffer 读取共享结构体字段，证明它看到的是同一份 sharedCounter。
        acspl_test::write_text_file(consumer, R"pro(! 读取 Buffer 0 写入的共享结构体字段。
INT result
result = sharedCounter.value
STOP
)pro");
        ACSPL controller;
        acspl_test::SimClock::reset();
        controller.HRAPL_Initialize(128, acspl_test::SimClock::read);
        controller.HRAPL_AddDBuffer(dbuf.u8string());
        controller.HRAPL_AddBuffer(0, ACSPL_TEST_SCRIPT);
        controller.HRAPL_AddBuffer(1, consumer.u8string());
        controller.HRAPL_CompileProject();
        for (unsigned id : {0u, 1u}) {
            const auto fault = controller.HRAPL_GetFault(id);
            acspl_test::expect(fault.empty(), "compile fault: " + fault);
        }
        // 先运行写入方，直到 STOP。Buffer 0 自己声明的 scratch 值为 7，nextValue() 返回 1。
        controller.HRAPL_StartBuffer(0);
        acspl_test::run_until_stop(controller, 0, 50);
        acspl_test::check_variable(controller, 0, {"localValue", 7});
        // 再启动读取方，result 应为共享结构体字段 sharedCounter.value = 7 + 1 = 8。
        controller.HRAPL_StartBuffer(1);
        acspl_test::run_until_stop(controller, 1, 50);
        acspl_test::check_variable(controller, 1, {"result", 8});
    });
}
