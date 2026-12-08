#include "Test.h" // 导入可以从 main 选择执行的测试。
#include "cli.hpp" // 导入处理 check、compile、run 和 debug 的入口。
#include <filesystem> // 拼接计时脚本的完整路径。
#include <iostream> // 输出测试命令的参数错误。
#include <string_view> // 识别测试命令。

int main(int argc, char** argv) { // 接收启动参数，选择 CLI 或测试。
    if (argc == 2 && std::string_view(argv[1]) == "test-flow") return Test::STEE_ControlFlow(); // 运行语义回归。
    if (argc == 2 && std::string_view(argv[1]) == "test-nesting") return Test::STEE_MixedNesting(); // 运行混合嵌套回归。
    if (argc == 2 && std::string_view(argv[1]) == "test-host") return Test::STEE_HostFunctions(); // 运行跨文件函数回归。
    if (argc == 2 && std::string_view(argv[1]) == "test-block") return Test::STEE_BlockSingleCycle(); // 运行多行合并测试。
    if (argc == 2 && std::string_view(argv[1]) == "test-compat") return Test::STEE_Compatibility(); // 运行兼容语义回归。
    if (argc == 2 && std::string_view(argv[1]) == "test-bus") return Test::STEE_BusDemo(); // 运行模拟总线回归。
    if (argc == 2 && std::string_view(argv[1]) == "test-load") return Test::STEE_LoadTiming(); // 运行单行负载测试。
    if (argc == 2 && std::string_view(argv[1]) == "test-runtime") return Test::STEE_RuntimeRegression(); // 运行库的恢复与故障回归。
    if (argc > 1 && std::string_view(argv[1]) == "bench") { // 允许从命令行指定计时 Buffer 文件。
        if (argc == 3) return Test::STEE_LineTiming(argv[2]); // 将文件路径传给计时测试。
        std::cerr << "Usage: acspl bench BUFFER_FILE\n"; // 提示所需参数。
        return 1; // 参数有误。
    } // 结束计时命令处理。
    if (argc > 1) return STEE_RunACSPLCLI(argc, argv); // 有额外参数时按 CLI 命令处理。

    // 只保留一条测试调用，其余保持注释。

    // 验证 C++ 类接口的 Buffer 隔离、断点、变量读写和复位。
    Test::STEE_ClassDemo();

    // 模拟总线周期，验证 TILL 等待和就绪后只发出一次 PTP 请求。
    Test::STEE_BusDemo();

    // 从头运行完整计时脚本，逐次测量每次 RT 调用，包括单行 100 条赋值。
    Test::STEE_LineTiming((std::filesystem::path(ACSPL_TEST_SOURCE_DIR) / "tests/timing.prg").u8string()); // 以字符串传入 Buffer 文件路径。

    // 单次调用采样，观察一行 10 条指令的耗时分布。
    Test::STEE_LoadTiming();

    // 演示 IF、ELSEIF、ELSE、WHILE、TILL、WAIT 与嵌套函数，打印运行结果。
    Test::STEE_ControlFlow();

    // 验证多层 WHILE、IF/ELSEIF/ELSE 和 FUNdemo 函数混合嵌套。
    Test::STEE_MixedNesting();

    // 验证 FUNdemo1、FUNdemo2、FUNdemo3 的参数传递和返回值。
    Test::STEE_HostFunctions();

    // 验证 BLOCK 中的三条源码语句由一次 RT 调用完成。
    Test::STEE_BlockSingleCycle();

    // 验证数组、结构体、子程序、系统时间、中断及运动开关。
    Test::STEE_Compatibility();

    // 验证运行时库的控制流、BLOCK 等待恢复和数值故障。
    Test::STEE_RuntimeRegression();
} // 程序退出码由选中的 CLI 命令或测试返回。
