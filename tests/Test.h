#pragma once // 防止同一编译单元重复包含本头文件。

#include <string> // 使用 UTF-8 路径字符串指定待加载的 Buffer。

/// 统一测试入口。返回 0 表示通过，非零表示失败。
namespace Test {

/// 演示 C++ 类接口，包括 Buffer、断点、变量和复位。
int STEE_ClassDemo();

/// 通过 ACSPL 库模拟总线周期，包括 TILL 和一次 PTP 请求。
int STEE_BusDemo();

/// 加载指定的 timing.prg 并编译整个工程，从头运行并测量每次 RT 调用。
int STEE_LineTiming(const std::string& buffer_file);

/// 运行控制流与等待示例并打印结果。
int STEE_ControlFlow();

/// 验证嵌套循环、分支与多层函数调用混合执行。
int STEE_MixedNesting();

/// 验证另一个 C++ 文件实现的零参数、单参数和双参数函数。
int STEE_HostFunctions();

/// 对照普通三行与 BLOCK 合并的周期数，并打印结果。
int STEE_BlockSingleCycle();

/// 验证数组、结构体字段、子程序、TIME、INTERRUPT 和 PTP 开关。
int STEE_Compatibility();

/// 对十条语句组成的单行负载逐次计时。
int STEE_LoadTiming();

/// 验证 ACSPL 库的控制流、等待恢复和故障锁存。
int STEE_RuntimeRegression();

} // 结束统一测试入口的命名空间。
