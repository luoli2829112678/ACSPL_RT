# HRAPL 使用手册

源码基线 `f888a09`。核对日期 2026-12-09。

HRAPL 提供 C++ Buffer 调度、脚本解释执行、原生 C++ 生成和轴控宿主桥接。本文中的 ACSPL+ 指 ACS Motion Control 的原厂语言 v3.14。示例按所在章节使用，完整脚本以 `STOP` 结束。

## 目录

- [宿主接口](#宿主接口)
- [脚本语法](#脚本语法)
- [数值、数组与矩阵函数](#数值数组与矩阵函数)
- [轴控指令和宿主桥接](#轴控指令和宿主桥接)
- [轴变量和系统时间](#轴变量和系统时间)
- [ACSPL+ 迁移差异](#acspl-迁移差异)

## 宿主接口

应用包含 `include/ACSPL.hpp`，并通过 `target_link_libraries(my_app PRIVATE ACSPL::ACSPL)` 链接 HRAPL 静态库。宿主串行调用同一个 `ACSPL` 对象，在每个调度周期更新输入、调用 `RT(id)`，再读取该周期的状态和输出。一个对象可以管理多个 Buffer，各 Buffer 的局部变量、执行位置和调试状态独立。

`include/ACSPL.hpp` 提供 28 个普通类方法、构造和析构各 1 个，以及 1 个命名空间内的宿主回调设置函数，共 31 个可用 C++ 接口。生成的 `acspl.h` 提供另外 2 个 C 入口。`functions/ACSPLHostFunctions.hpp` 单独声明 63 个 C 链接桥接函数，供脚本执行器与数值、轴控宿主实现对接。

### 对象、编译和执行许可

下表中的 `BufferId` 是 `unsigned`。`Clock` 是 `std::uint64_t (*)()`，回调返回单调纳秒时间。示例假设已有一个名为 `controller` 的 `ACSPL` 对象，Buffer 编号为 `id`。

| 接口签名 | 用法与条件 |
|---|---|
| `ACSPL();` | `ACSPL controller;` 创建空控制器。仅构造时词法单元上限为 512，`TIME` 的时钟起点设为构造时刻。 |
| `~ACSPL();` | 离开作用域时释放所有 Buffer、编译结果和存储。销毁前结束宿主对该对象的周期调用。 |
| `ACSPL(const ACSPL&) = delete;` | 对象禁止复制构造。把 `ACSPL&` 交给需要访问同一个控制器的代码。 |
| `ACSPL& operator=(const ACSPL&) = delete;` | 对象禁止复制赋值。各控制器由宿主分别创建和管理。 |
| `void HRAPL_Initialize(std::size_t max_line_tokens = 128, Clock clock = nullptr);` | `controller.HRAPL_Initialize(640);` 清空全部 Buffer 和诊断，设置普通单行或整个 `BLOCK` 的词法单元上限，并重置 `TIME` 的起点。上限必须大于 0。时钟为空时使用主机单调时钟。 |
| `void HRAPL_AddBuffer(BufferId id, const std::string& path);` | `controller.HRAPL_AddBuffer(id, "host-demo.pro");` 从 UTF-8 路径读取源码快照，注册为 `not_compiled`。重号或文件读取失败会抛出异常，读取失败时注册表保持原样。脚本编辑后需要重新载入快照。 |
| `void HRAPL_CompileBuffer(BufferId id);` | `controller.HRAPL_CompileBuffer(id);` 对应 `#C`。编译停止的 Buffer，核对与其他已编译 Buffer 的 `GLOBAL` 声明。成功时采用新的编译结果并初始化局部变量，失败时保留原结果。调用后检查 `HRAPL_GetFault(id)`。 |
| `void HRAPL_CompileProject();` | `controller.HRAPL_CompileProject();` 在所有 Buffer 停止时批量编译并链接 `GLOBAL`。仅全部成功时替换工程编译结果。任一失败时保留原有执行状态和变量，逐个查询已注册编号以定位错误。 |
| `void HRAPL_EnableBuffer(BufferId id);` | `controller.HRAPL_EnableBuffer(id);` 给予执行许可。新增 Buffer 默认允许执行。重新启用挂起的 Buffer 后可显式调用 `HRAPL_ResumeBuffer(id)`。 |
| `void HRAPL_DisableBuffer(BufferId id);` | `controller.HRAPL_DisableBuffer(id);` 撤销执行许可。正在执行的 Buffer 挂起并保留当前位置，后续 `RT(id)` 返回当前状态和空输出。 |
| `bool HRAPL_IsBufferEnabled(BufferId id) const;` | `if (controller.HRAPL_IsBufferEnabled(id)) { /* 可按状态调度 */ }` 查询宿主的执行许可。是否已编译或正在执行由 `HRAPL_GetStatus(id)` 判断。 |

### 运行、单步与断点

| 接口签名 | 用法与条件 |
|---|---|
| `void HRAPL_StartBuffer(BufferId id);` | `controller.HRAPL_StartBuffer(id);` 对应 `#X`。停止时从首个执行单元开始，保留现有变量。挂起时从保存位置继续。尚未编译时先编译。沿用该 Buffer 的断点启用设置。 |
| `void HRAPL_DebugBuffer(BufferId id);` | `controller.HRAPL_DebugBuffer(id);` 对应 `#XD`，按需编译并启用该 Buffer 的断点。之后再用 `HRAPL_StartBuffer` 也会命中断点。停止和重置保留这一设置。 |
| `void HRAPL_StepBuffer(BufferId id);` | `controller.HRAPL_StepBuffer(id);` 对应 `#XS`。停止时按需编译、定位首行并挂起。已挂起时请求下一次 `RT(id)` 执行一个周期，然后再次挂起或进入结束状态。跨周期等待可继续单步。 |
| `void HRAPL_PauseBuffer(BufferId id);` | `controller.HRAPL_PauseBuffer(id);` 对应 `#P`。挂起正在运行的 Buffer，保留变量和执行位置。 |
| `void HRAPL_ResumeBuffer(BufferId id);` | `controller.HRAPL_ResumeBuffer(id);` 在已获执行许可时恢复挂起前的调度方式。当前未挂起时直接返回。命中断点后的恢复允许越过当前断点一次。 |
| `void HRAPL_StopBuffer(BufferId id);` | `controller.HRAPL_StopBuffer(id);` 对应 `#S`。停止执行并取消等待，保留编译结果及变量。已编译 Buffer 进入 `compiled`。 |
| `TickResult RT(BufferId id);` | `const auto tick = controller.RT(id);` 推进一个调度周期。普通情况下执行一个源码行或 `BLOCK`，分号组合共享执行单元。等待或块内循环可以跨周期并保留位置。 |
| `void HRAPL_SetBreakpoint(BufferId id, std::size_t source_line);` | `controller.HRAPL_SetBreakpoint(id, 4);` 在源码第 4 行设断点。行号从 1 开始，必须位于原始源码范围内。执行到有效单元首行、且已启用断点时才会命中。`BLOCK` 断点设在其首行。 |
| `void HRAPL_ClearBreakpoint(BufferId id, std::size_t source_line);` | `controller.HRAPL_ClearBreakpoint(id, 4);` 移除对应断点。已挂起的 Buffer 仍由宿主显式恢复。 |
| `std::vector<std::size_t> HRAPL_GetBreakpoints(BufferId id) const;` | `const auto lines = controller.HRAPL_GetBreakpoints(id);` 以升序返回全部已设置断点。 |
| `std::optional<std::size_t> HRAPL_GetBreakpointPosition(BufferId id) const;` | `if (const auto line = controller.HRAPL_GetBreakpointPosition(id)) { /* 显示 *line */ }` 仅在命中断点造成的挂起期间有值。普通暂停、等待或单步后可用 `HRAPL_GetSourceLine(id)` 查询最近执行行。 |

首次通过 `HRAPL_StartBuffer` 正常启动的 Buffer 即使已设置断点，也要在执行过 `HRAPL_DebugBuffer` 后才能依断点挂起。按需编译失败时，`HRAPL_StartBuffer`、`HRAPL_DebugBuffer` 和 `HRAPL_StepBuffer` 返回且 Buffer 仍为 `not_compiled`。错误通过 `HRAPL_GetFault(id)` 查询。对未知编号、禁用的 Buffer 或已在运行的 Buffer 执行启动类操作，仍可能收到参数或调用顺序异常。

### 周期状态、故障和变量

| `ACSPL::Status` | PST 基本值 | 调用 `RT(id)` 时的含义 |
|---|---|---|
| `not_compiled` | `0x00` | 未编译或编号未注册。返回当前状态、空运动请求及零次中断。 |
| `compiled` | `0x01` | 已编译且主程序未执行。若已启用 `ON`，周期调用可扫描条件并开始自动例程。 |
| `running` | `0x03` | 正常执行、执行自动例程或处于 `TILL`、`WAIT`。 |
| `suspended` | `0x07` | 暂停、命中断点或单步结束。周期调用保留位置，并返回空运动请求及零次中断。 |

`TickResult` 的 `status` 是周期结束时的状态。`move` 为 `std::optional<Move>`，单轴 `PTP` 运行时可读到 `axis`、`target`、`relative` 和 `velocity`。`relative` 为真时 `target` 表示位移，否则表示位置，单位由宿主约定。`velocity` 仅在指定 `/v` 时有值。轴指令在该周期已经调用宿主桥接函数，使用 `move` 作为第二个动作入口时应避免重复下发。`interrupts` 为该周期的 `INTERRUPT` 次数，由宿主消费。

| 接口签名 | 用法与条件 |
|---|---|
| `Status HRAPL_GetStatus(BufferId id) const;` | `auto state = controller.HRAPL_GetStatus(id);` 查询状态，未注册的编号返回 `not_compiled`。脚本 `STOP`、手动停止和运行故障都可能返回 `compiled`，应结合故障查询判断完成原因。 |
| `std::uint32_t HRAPL_GetProgramState(BufferId id) const;` | `const auto pst = controller.HRAPL_GetProgramState(id);` 获取 PST 位掩码。基本位 `0x01`、`0x02`、`0x04` 对应 `#COMPILED`、`#RUN`、`#SUSPEND`，自动例程活动时另置 `0x80` (`#AUTO`)。 |
| `bool HRAPL_IsWaiting(BufferId id) const;` | `controller.HRAPL_IsWaiting(id)` 查询当前保留的执行位置是否等待 `TILL` 或 `WAIT`。处于等待的运行中 Buffer 仍为 `running`。 |
| `bool HRAPL_IsTimedWaiting(BufferId id) const;` | `controller.HRAPL_IsTimedWaiting(id)` 判断是否有活动计时，包含 `WAIT` 和已经启动超时计时的 `TILL`。暂停时可保留计时状态，继续执行时再检查到期。 |
| `std::size_t HRAPL_GetSourceLine(BufferId id) const;` | `const auto line = controller.HRAPL_GetSourceLine(id);` 读取最近执行的源码行。尚未执行时是 `0`，运行故障时代表出错语句所在行。断点位置用 `HRAPL_GetBreakpointPosition(id)` 查询。 |
| `std::string HRAPL_GetFault(BufferId id) const;` | `const auto fault = controller.HRAPL_GetFault(id);` 读出编译或运行故障，无故障时为空。编译错误包含可用的 Buffer 编号、脚本路径、行号和原因。无 Buffer 关联的工程编译错误可以用任意编号查询。 |
| `double HRAPL_GetVariableValue(BufferId id, std::string_view name) const;` | `const auto pos = controller.HRAPL_GetVariableValue(id, "pos");` 在已编译 Buffer 中读取数值标量或数值常量，变量名不区分大小写。数组和字符串没有该接口对应的宿主读法。 |
| `void HRAPL_SetVariableValue(BufferId id, std::string_view name, double value);` | `controller.HRAPL_SetVariableValue(id, "ready", 1);` 写入已编译 Buffer 的数值标量，可作为下一周期输入。`INT` 值向零截断后检查有符号 32 位范围。常量、字符串、数组和不存在的名称不可写。 |
| `void HRAPL_ClearBufferVariables(BufferId id);` | `controller.HRAPL_ClearBufferVariables(id);` 对已编译且停止的 Buffer 清零局部存储，包括局部数组。共享的 `GLOBAL` 数值和字符串保留。需要再次应用声明中的初值时重新编译。 |
| `void HRAPL_ResetBuffer(BufferId id);` | `controller.HRAPL_ResetBuffer(id);` 对应 `#SR`。停止、清除该 Buffer 的诊断、丢弃编译结果及局部变量，保留已载入的源码快照、原有断点和宿主执行许可。下一次启动可以按需编译。 |

Debug 和 Release 采用相同的故障契约。`HRAPL_CompileBuffer` 和 `HRAPL_CompileProject` 的返回类型均为 `void`，编译失败记录诊断后返回。在 `HRAPL_GetFault(id)` 中可看到例如 `Buffer 0 (host-demo.pro): line 2: unknown variable: SS`。若带有旧编译结果，失败后 `HRAPL_GetStatus(id)` 仍可能是 `compiled`。成功编译、启动已有程序或重置 Buffer 会清除该 Buffer 的编译诊断。运行故障经 `RT(id)` 停止程序，通过 `HRAPL_GetFault(id)` 读取，例如 `line 2: division by zero`。对多数需要已注册编号的宿主操作，错误编号仍会抛出 `std::out_of_range`。文件加载、非法参数和某些调度顺序错误同样可能抛出异常。

### C++ 完整调用示例

将下面的脚本保存为 `host-demo.pro`，并从其所在目录运行示例程序。

```text
INT ready
REAL pos
TILL ready
pos = 100
STOP
```

```cpp
#include "ACSPL.hpp"
#include <exception>
#include <iostream>

int main() {
    try {
        constexpr ACSPL::BufferId id = 0;
        ACSPL controller;
        controller.HRAPL_Initialize();
        controller.HRAPL_AddBuffer(id, "host-demo.pro");
        controller.HRAPL_CompileProject();
        if (const auto fault = controller.HRAPL_GetFault(id); !fault.empty()) {
            std::cerr << fault << '\n';
            return 1;
        }
        controller.HRAPL_StartBuffer(id);

        for (unsigned cycle = 0; cycle < 8; ++cycle) {
            if (cycle == 2) controller.HRAPL_SetVariableValue(id, "ready", 1);
            const auto tick = controller.RT(id);
            if (const auto fault = controller.HRAPL_GetFault(id); !fault.empty()) {
                std::cerr << fault << '\n';
                return 1;
            }
            if (tick.status == ACSPL::Status::compiled) {
                std::cout << controller.HRAPL_GetVariableValue(id, "pos") << '\n';
                return 0;
            }
        }
        std::cerr << "脚本未在演示周期内结束\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
```

前两个周期保留在 `TILL`，第 3 个周期由宿主写入 `ready = 1` 后继续，第 5 个周期执行 `STOP` 并输出 `100`。该循环是有界示例。实际总线每次进入周期回调时执行一次 `RT(id)`。

### 单轴 ENABLE 回调

```cpp
namespace acspl::host {
using EnableHandler = int (*)(std::uint32_t axis) noexcept;
void HRAPL_SetEnableHandler(EnableHandler handler) noexcept;
}
```

`acspl::host::HRAPL_SetEnableHandler(handler)` 配置单轴 `ENABLE` 的驱动入口。回调返回 `0` 表示成功，返回其他值时脚本记录运行故障。传 `nullptr` 恢复默认桥接行为。同一个链接实例的所有 Buffer 和原生上下文共享该回调。多轴或 `ENABLE ALL` 走 `HRAPL_AxisEnable` 桥接。回调在执行该指令的周期同步调用，要用可在宿主调度线程执行的实现。默认轴控桥接按 `DEBUG_API` 输出日志，此宏默认 `1`，设为 `0` 后需重新编译。

```cpp
#include "ACSPL.hpp"

// 示例回调接受 0 号轴。实际项目在此调用已接好的驱动接口。
int HRAPL_EnableExample(std::uint32_t axis) noexcept {
    return axis == 0 ? 0 : 1;
}

void HRAPL_InstallEnableExample() {
    acspl::host::HRAPL_SetEnableHandler(HRAPL_EnableExample);
}

void HRAPL_RemoveEnableExample() {
    acspl::host::HRAPL_SetEnableHandler(nullptr);
}
```

### 生成的原生 C 接口

使用 `HRAPL_Test compile SOURCE OUTPUT_DIR` 生成 `acspl.cpp` 和 `acspl.h`。生成的实现由 C++17 编译器构建，头文件提供可由 C 或 C++ 应用调用的 C 链接入口。脚本使用轴控指令或宿主数值函数时，将对应桥接实现一并链接。同一生成程序可以建立多个独立 `ACSPL_Context`，通常每个上下文由一个调度线程使用。

| 接口签名 | 用法与条件 |
|---|---|
| `void ACSPL_Init(ACSPL_Context *c, ACSPL_Clock clock_ns, uint64_t budget_ns);` | `ACSPL_Init(&ctx, monotonic_clock_ns, 0);` 初始化或复位上下文，写入脚本变量初值。`ACSPL_Clock` 为 `uint64_t (*)(void)`。非零预算必须提供时钟，否则设置 `ACSPL_BAD_STATE`。无时钟时，脚本计时使用系统单调时钟。 |
| `ACSPL_Status ACSPL_RT(ACSPL_Context *c);` | `ACSPL_Status status = ACSPL_RT(&ctx);` 在输入采样后，每周期执行一次。返回 `ACSPL_RUNNING`、`ACSPL_WAITING`、`ACSPL_DONE` 或 `ACSPL_FAULT`。`c` 为空时返回 `ACSPL_FAULT`。故障上下文应由宿主处理或重新初始化。 |

`ctx.vars[ACSPL_VAR_READY]` 可用生成的槽位常量写入输入。槽位常量名称与脚本变量对应，`INT` 槽应写入 int32 范围内的整数。读取 `ctx.source_line` 和 `ctx.error` 定位故障。`ctx.move_count` 为 1 时 `ctx.move` 有有效单轴 `PTP` 输出，`ctx.interrupt_count` 为该周期的中断次数。发生故障时返回的运动和中断计数清零，当前周期已执行的赋值和宿主调用可能已经生效。`STOP` 返回 `ACSPL_DONE`。含 `ON` 的脚本在正常结束后继续周期调用时仍可扫描自动例程条件。

`budget_ns` 是单次原生 `ACSPL_RT` 执行预算，单位为纳秒。有效时钟配合零预算可记录 `last_ns`、`peak_ns` 而不检查超时。超出非零预算后在当前执行单元返回时锁存 `ACSPL_OVERRUN`，提前发生的数值故障优先记录。`ACSPL_NUMERIC` 包括除零、非有限值和整数越界，`ACSPL_CALL_STACK` 表示子程序栈错误，`1117` 表示正常执行流直接到达 `ON`，`1208`、`1209` 分别表示 `FASTCALL` 路径缺少 `RET` 和直接进入函数定义，`3114` 表示执行到末尾仍未执行 `STOP`。计时预算覆盖被调度的脚本执行工作，实际总线周期还要计入通信、采样和主机应用的开销。

```c
#include "acspl.h"

static ACSPL_Context ctx;

void HRAPL_InitExample(void) {
    ACSPL_Init(&ctx, 0, 0);
}

ACSPL_Status HRAPL_RunExampleCycle(int ready) {
    ctx.vars[ACSPL_VAR_READY] = ready;
    return ACSPL_RT(&ctx);
}
```

此示例与前面的 `host-demo.pro` 一起生成。每份生成程序对应一个静态脚本。多 Buffer 的启动、暂停及恢复由 C++ 控制器接口调度。

### 命令行

下列命令由 `HRAPL_Test` 执行。Windows 可执行文件常见位置为 `build/HRAPL_Test.exe` 或 `build/Release/HRAPL_Test.exe`，按所用 CMake 生成器选择。

`int HRAPL_RunACSPLCLI(int argc, char** argv)` 是声明在 [命令行头文件](../src/cli.hpp) 中的工具入口。示例程序用 `if (argc > 1) return HRAPL_RunACSPLCLI(argc, argv);` 将进程参数交给命令行解析，并把返回码传回操作系统。

```text
HRAPL_Test --help
HRAPL_Test check SOURCE [--max-line-tokens N]
HRAPL_Test compile SOURCE OUTPUT_DIR [--max-line-tokens N]
HRAPL_Test run SOURCE [--set NAME=VALUE] [--max-ticks N] [--max-line-tokens N]
HRAPL_Test debug SOURCE [--set NAME=VALUE] [--max-ticks N] [--max-line-tokens N]
```

| 命令 | 示例与结果 |
|---|---|
| `--help` | `HRAPL_Test --help` 输出命令用法。无参数运行 `HRAPL_Test` 时执行项目配置的示例脚本。 |
| `check` | `HRAPL_Test check host-demo.pro` 校验源码并输出执行行数及变量数，失败时报告路径、可用行号和原因。运行时才取值的表达式可能在执行时故障。 |
| `compile` | `HRAPL_Test compile host-demo.pro build/generated` 写入原生 C 头文件和 C++ 实现。构建目标代码时将输出目录加入头文件路径。 |
| `run` | `HRAPL_Test run host-demo.pro --set ready=1` 模拟周期执行并打印源码行、状态及最终变量。退出码 `0` 为完成，`1` 为错误，`2` 为无定时器的等待输入，`3` 为达到周期上限。 |
| `debug` | `HRAPL_Test debug host-demo.pro --max-ticks 60` 进入交互调试。`break 4` 在可执行行设断点，`continue` 继续，`step` 执行一个周期，`where` 看下一执行位置，`list` 列执行行和断点，`delete 4` 删除断点，`vars` 列标量，`print ready` 和 `set ready 1` 读写数值，`help` 显示帮助，`quit` 结束会话。 |

`--max-line-tokens` 默认 `128`，参数必须为正整数。`--max-ticks` 默认 `10000`，适用于 `run` 和调试器每次 `continue`。`--set NAME=VALUE` 可重复给出，运行和调试入口在脚本开始前依次写入数值变量。仓库的 `examples/axis_motion.pro` 有一行组合了多条赋值，使用该脚本做 CLI 检查、生成或运行时可显式加 `--max-line-tokens 640`。

## 脚本语法

表中列出编译器支持的写法。标为部分实现的条目以说明所列的边界为准。脚本数值赋值与宿主变量写入采用各自的类型转换规则。

### 源码书写

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| 程序行与分号 | 已实现 | 执行单元内按顺序执行。等待或循环可跨周期，声明须独占一行。 | <code>INT a, b</code><br><code>a = 1; b = a + 2</code><br><code>STOP</code> | src/compiler.cpp:1520 |
| 行尾注释与空行 | 已实现 | 引号外的 ! 开始注释。空行和注释没有执行周期，字符串中的 ! 原样保留。 | <code>INT count</code><br><code>count = 2 ! 初始计数</code><br><code>DISP &quot;Ready!&quot;</code><br><code>STOP</code> | src/compiler.cpp:79 |
| 标识符与保留字 | 部分实现 | 名称接受 ASCII 字母或下划线开头。检查关键字及已注册的若干指令，但保留字集合未覆盖整套原厂词表。 | <code>INT counter1, _local</code><br><code>counter1 = 5</code><br><code>_local = counter1</code><br><code>STOP</code> | src/compiler.cpp:532 |
| 关键字与名称大小写 | 部分实现 | HRAPL 的关键字、变量名和标签名都不区分大小写。字符串和 ASCII 字符常量保留原字节。 | <code>int Counter</code><br><code>counter = 2</code><br><code>COUNTER = Counter + 1</code><br><code>stop</code> | src/compiler.cpp:79 |
| 源码编码与词法预算 | HRAPL 扩展 | 源码读取兼容 UTF-8 BOM 与 CRLF，宿主默认限制普通行或整个 BLOCK 为 128 个词法单元。 | <code>HRAPL_Test check program.pro --max-line-tokens 256</code> | src/compiler.cpp:1769 |
| 轴号与轴组参数 | 部分实现 | 编译器支持 0～63 的轴号、AXISDEF 常量与括号轴组。单独的 INT 向量也可作支持该参数的轴指令的轴列表。可用参数规则见轴控目录。 | <code>AXISDEF X = 0, Y = 1</code><br><code>ENABLE (X,Y)</code><br><code>STOP</code> | src/compiler.cpp:874 |
| AXISDEF 轴名别名 | 部分实现 | 在 Buffer 级定义 0～63 的常量，可逗号分隔多个定义，并可用于一般表达式。按本 Buffer 的符号表解析。 | <code>AXISDEF X = 0, Y = 1</code><br><code>INT axis_number</code><br><code>axis_number = Y</code><br><code>STOP</code> | src/compiler.cpp:1899 |

### 数据类型与作用域

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| INT 与 REAL 声明 | 已实现 | 同一声明可列出多个同类型变量。INT 保存有符号 int32 范围内的值，REAL 保存有限 binary64。 | <code>INT count, mode</code><br><code>REAL position</code><br><code>position = 1.25</code><br><code>STOP</code> | src/compiler.cpp:604 |
| REAL 到 INT 赋值 | 已实现 | 脚本普通赋值及数值初值使用最近整数，正负的半整数向远离零的方向取整，越界或非有限值报错。数值宿主写接口仍截去小数部分。 | <code>INT positive, negative</code><br><code>positive = 2.6</code><br><code>negative = -2.5</code><br><code>STOP</code> | src/runtime.cpp:543 |
| 编译期初值 | 已实现 | 标量可使用单个数值或已声明常量。数组使用嵌套括号并检查元素数，字符串初值使用双引号。未指定值从零或空字符串开始。 | <code>INT mode = 2</code><br><code>REAL values(2)(2) = ((1,2),(3,4))</code><br><code>STRING title(8) = &quot;Ready&quot;</code><br><code>STOP</code> | src/compiler.cpp:577 |
| 数值 CONST | 已实现 | 支持 INT CONST、REAL CONST 与 GLOBAL 常量。声明值可由常量表达式计算。常量不能作为赋值目标。 | <code>INT CONST N = 2 + 3</code><br><code>REAL CONST Scale = 0.5</code><br><code>REAL samples(N)</code><br><code>samples(0) = Scale</code><br><code>STOP</code> | src/compiler.cpp:622 |
| LOCAL 与默认 Buffer 作用域 | 已实现 | 支持 LOCAL REAL 与 REAL LOCAL、默认局部以及省略类型的 LOCAL INT 默认写法。编译时建立 Buffer 私有存储。 | <code>LOCAL REAL offset</code><br><code>INT LOCAL count</code><br><code>REAL gain</code><br><code>count = 2</code><br><code>STOP</code> | src/compiler.cpp:604 |
| GLOBAL 数值和字符串 | 部分实现 | C++ 工程按同名、同类型与同尺寸链接 INT、REAL、数组、MATRIX 或 STRING。变量共用首次链接的存储与初值，后续同名声明只核对形状和类型，GLOBAL CONST 还会比较数值。生成的单脚本上下文各自保存变量。 | <code>! Buffer 0 和 Buffer 1 均声明</code><br><code>GLOBAL INT sharedCounter</code><br><code>GLOBAL STRING state(16)</code><br><code>sharedCounter = sharedCounter + 1</code><br><code>STOP</code> | src/system.cpp:89 |
| 普通变量赋值 | 已实现 | 支持向可写用户标量、数组元素、字段和字符串赋值。系统变量的能力另外按各自条目列出。 | <code>INT x</code><br><code>x = 4 + 2</code><br><code>STOP</code> | src/compiler.cpp:1436 |

### 数组、矩阵、结构体与字符串

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| 一维、二维数组声明和下标 | 已实现 | 尺寸须为正整数常量表达式。访问时检查每个下标是否为整数且在范围内。编译存储上限为每 Buffer 1048576 槽。 | <code>REAL sample(10), data(2)(3)</code><br><code>data(1)(2) = 5</code><br><code>sample(0) = data(1)(2)</code><br><code>STOP</code> | src/compiler.cpp:563 |
| 数组维度 DIM1 与 DIM2 | 已实现 | 通过点号维度选择器获取编译期长度。对应维不存在时编译报错。 | <code>REAL data(2)(3)</code><br><code>INT rows, columns</code><br><code>rows = data.DIM1</code><br><code>columns = data.DIM2</code><br><code>STOP</code> | src/compiler.cpp:436 |
| 系统数组后缀索引 | 宿主占位 | 已注册的轴查询允许相应索引写法，值由宿主桥接提供。默认打印查询并返回 0。 | <code>REAL pos</code><br><code>pos = FPOS0</code><br><code>pos = FPOS(0)</code><br><code>STOP</code> | src/compiler.cpp:266 |
| STRUCT 类型和字段 | 部分实现 | 在当前脚本 Buffer 声明 STRUCT 类型，支持数字标量、数组、STRING 和已定义的嵌套类型。MATRIX 字段和递归类型不可用。 | <code>STRUCT Sample {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;INT count</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;REAL trace(2)</code><br><code>}</code><br><code>Sample meas</code><br><code>STOP</code> | src/compiler.cpp:1816 |
| STRUCT 实例与点号访问 | 已实现 | 按字段和下标读写，字段数据在声明时建立。标量、数组及一些常量初值可在类型定义时设置。 | <code>STRUCT Sample {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;REAL trace(2)</code><br><code>}</code><br><code>Sample meas</code><br><code>meas.trace(1) = 7</code><br><code>STOP</code> | src/compiler.cpp:308 |
| STRUCT 数组与嵌套数组 | 已实现 | 支持结构体实例的一维数组以及嵌套实例各自的下标。每个实例保有独立字段存储。 | <code>STRUCT Cell {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;INT value</code><br><code>}</code><br><code>STRUCT Row {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;Cell part(2)</code><br><code>}</code><br><code>Row items(2)</code><br><code>items(1).part(0).value = 5</code><br><code>STOP</code> | src/compiler.cpp:656 |
| STRING 与 STRING 数组 | 已实现 | 每个字符串容量为 1～254 字节。超出容量的初始化或写入报错。公开数值变量接口不读写字符串，脚本可通过 DISP 输出。 | <code>STRING message(16), titles(8)(2) = (&quot;Hi&quot;,&quot;Bye&quot;)</code><br><code>message = titles(0)</code><br><code>STOP</code> | src/compiler.cpp:604 |
| STRING 拼接与比较 | 部分实现 | 按字节区分大小写，支持拼接和整体比较括号。比较左侧单独用括号包住拼接子式的形态尚不支持。 | <code>STRING text(16), head(8) = &quot;Re&quot;, tail(8) = &quot;ady&quot;</code><br><code>INT ready</code><br><code>text = head + tail</code><br><code>ready = (text = &quot;Ready&quot;)</code><br><code>STOP</code> | src/compiler.cpp:396 |
| MATRIX 二维数据 | 已实现 | 验证二维尺寸及初始化形状。矩阵可使用普通二维下标访问，按行连续存储。 | <code>MATRIX m(2)(2) = ((1,2),(3,4))</code><br><code>m(1)(0) = 10</code><br><code>STOP</code> | src/compiler.cpp:635 |
| MATRIX 运算符与执行粒度 | 部分实现 | 重载 +、-、*、.*、/ 支持单个矩阵运算，矩阵乘标量时标量算式可加括号。编译检查形状，结果成功后写回。每条运算在一个执行单元完成。 | <code>MATRIX A(2)(2) = ((1,2),(3,4)), B(2)(2)</code><br><code>B = A .* A</code><br><code>B = B * (1 + 1)</code><br><code>STOP</code> | src/compiler.cpp:1321 |

### 数值与位表达式

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| 十进制、十六进制与二进制常量 | 已实现 | 接受 E 指数、0X/0B 前缀。非十进制整数按 32 位字解析并解释符号位。 | <code>INT mask</code><br><code>REAL level</code><br><code>mask = 0x10 &#124; 0b0011</code><br><code>level = 2.5E-2</code><br><code>STOP</code> | src/compiler.cpp:1709 |
| ASCII 字符常量 | 已实现 | 保留大小写和引号内的 !。一个字符对应 0～127 的 ASCII 值。 | <code>INT code</code><br><code>code = &#x27;A&#x27;</code><br><code>STOP</code> | src/compiler.cpp:1709 |
| 算术和优先级 | 部分实现 | 表达式使用 binary64。支持 +、-、*、/ 和 %，除法和取模为真实数运算，除零和非有限结果报错。INT 赋值单独作转换。 | <code>REAL x, r</code><br><code>x = (1 + 2) * 2 / 3</code><br><code>r = 5.5 % 2</code><br><code>STOP</code> | src/runtime.cpp:232 |
| 比较与条件组合 | 已实现 | 赋值和表达式中的等号由上下文区分。比较结果可用于算术、按位运算和分支。 | <code>INT result</code><br><code>result = (2 &lt;= 3) &amp; (4 &lt;&gt; 5)</code><br><code>STOP</code> | src/compiler.cpp:57 |
| 按位与、或、异或及移位 | 已实现 | 二元 ~ 为异或。使用有符号 32 位字表示结果，右移做符号扩展，移位量须为 0～31 的整数。 | <code>INT mask</code><br><code>mask = ((0x10 &#124; 0b11) ~ 1) &lt;&lt; 1</code><br><code>STOP</code> | src/runtime.cpp:233 |
| 一元负号、位取反、逻辑非 | 已实现 | 按原厂优先级先处理括号和选位，再处理一元运算。也接受一元正号。 | <code>INT mask, flag</code><br><code>mask = ~0x10</code><br><code>flag = ^0</code><br><code>STOP</code> | src/compiler.cpp:448 |
| INT 后置自增 | 已实现 | 可单独执行或嵌入表达式。表达式使用自增前的值，目标支持 INT 标量、数组元素和字段。越界报错。 | <code>INT counter = 2, before</code><br><code>before = counter++</code><br><code>counter++</code><br><code>STOP</code> | src/compiler.cpp:429 |
| 用户整数选位和位赋值 | 已实现 | 支持数字、命名常量及括号内的整数选位表达式。写位目标必须为 INT，其他位保持原值。 | <code>INT word, selected</code><br><code>word.(2 + 1) = 4</code><br><code>selected = word.3</code><br><code>STOP</code> | src/compiler.cpp:409 |
| 系统状态命名位与系统 I/O | 部分实现 | 环境登记了常见轴状态位名。轴状态值由宿主入口提供，默认 0。原厂系统 I/O 如 OUT 位写入未在该编译器中实现。 | <code>INT moving</code><br><code>moving = MST(0).#MOVE</code><br><code>STOP</code> | src/compiler.cpp:272 |

### 流程控制与同步

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| IF、ELSEIF、ELSE、END | 已实现 | 支持多行、嵌套以及行内分支。条件为非零时成立。 | <code>INT mode = 1, result</code><br><code>IF mode = 0</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;result = 2</code><br><code>ELSEIF mode = 1</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;result = 5</code><br><code>ELSE</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;result = 9</code><br><code>END</code><br><code>STOP</code> | src/compiler.cpp:782 |
| 行内 IF | 已实现 | 可插入以分号分隔的语句，同一行内用 END 收尾。条件或语句含易歧义括号时可改为多行写法。 | <code>INT n = 1</code><br><code>IF n = 1 n = 3; END</code><br><code>STOP</code> | src/compiler.cpp:1478 |
| WHILE 与 END | 已实现 | 每轮重新求值。普通执行和 BLOCK 内的循环回跳均会保留位置供下一周期继续。 | <code>INT n</code><br><code>WHILE n &lt; 3</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;n++</code><br><code>END</code><br><code>STOP</code> | src/compiler.cpp:782 |
| LOOP 与 END | 已实现 | 入口计算次数，按最近整数转换。运行时按调用层保存循环状态。 | <code>INT n</code><br><code>LOOP 3</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;n++</code><br><code>END</code><br><code>STOP</code> | src/runtime.cpp:585 |
| SWITCH、CASE、DEFAULT | 已实现 | 要求 INT 选择表达式和互不重复的 INT 常量分支。DEFAULT 可省略。分支 END 与 SWITCH 的 END 各自收尾。 | <code>INT mode = 1, result</code><br><code>SWITCH mode</code><br><code>CASE 1:</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;result = 5</code><br><code>END</code><br><code>DEFAULT:</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;result = 9</code><br><code>END</code><br><code>END</code><br><code>STOP</code> | src/compiler.cpp:759 |
| BLOCK 与 END | 部分实现 | 支持普通命令和 IF、WHILE、LOOP、SWITCH。等待或回跳携带内部位置跨周期。禁止嵌套 BLOCK、块内标签和声明。 | <code>INT n</code><br><code>BLOCK</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;n = 2</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;n = n + 3</code><br><code>END</code><br><code>STOP</code> | src/compiler.cpp:1860 |
| 标签与 GOTO | 已实现 | 标签在 Buffer 层级可前向引用。可把标签和命令写在同一行。编译时检查标签是否存在。 | <code>INT n</code><br><code>GOTO Report</code><br><code>n = 99</code><br><code>Report: n = 7</code><br><code>STOP</code> | src/compiler.cpp:1849 |
| CALL 与子程序 RET | 已实现 | 只在同一 Buffer 调用，支持嵌套及回到同一行的下一条命令。调用层上限 32。 | <code>INT n</code><br><code>CALL AddOne; n = n + 2</code><br><code>STOP</code><br><code>AddOne:</code><br><code>n++</code><br><code>RET</code> | src/runtime.cpp:613 |
| WAIT 延时 | 已实现 | 首次求值并记录截止条件，后续 RT 轮询，不阻塞等待。负时长触发错误。 | <code>WAIT 20</code><br><code>STOP</code> | src/runtime.cpp:431 |
| TILL 条件等待及超时 | 已实现 | 条件未成立时保留当前命令，带超时的等待到期后继续。公开 Buffer 状态保持 running，可另查询等待标志。 | <code>INT ready</code><br><code>TILL ready = 1, 20</code><br><code>STOP</code> | src/runtime.cpp:635 |
| TIME 时基 | 已实现 | 使用宿主单调时钟，同一个周期内的 TIME 读取一致。C++ 类从创建或初始化起计，生成 C 从 ACSPL_Init 起计。 | <code>REAL elapsed</code><br><code>elapsed = TIME</code><br><code>STOP</code> | src/runtime.cpp:207 |
| ON 与自动例程 RET | 部分实现 | 条件由假变真时触发。已编译的空闲 Buffer 也可运行 ON，按源码顺序选择，例程执行期间不再嵌套触发。只支持 Buffer 层级的 ON。 | <code>INT ready, count</code><br><code>STOP</code><br><code>ON ready = 1</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;count++</code><br><code>RET</code> | src/runtime.cpp:476 |
| STOP 本 Buffer | 已实现 | 无参数 STOP 完成当前 Buffer 的脚本，保留已编译代码、变量和调试设置。未执行 STOP 直接走到程序末尾触发 3114。 | <code>INT n</code><br><code>n = 1</code><br><code>STOP</code> | src/runtime.cpp:447 |
| DISP 标量与格式化 | 部分实现 | 支持数值、STRING、宽度、精度和常见转义。输出发到宿主 stdout，宽度和精度上限 1024，拒绝脚本自定义函数作为参数。 | <code>STRING title(8) = &quot;Ready&quot;</code><br><code>DISP &quot;value=%.2f, state=%s&quot;, 1.25, title</code><br><code>STOP</code> | src/compiler.cpp:1222 |
| INTERRUPT 宿主事件 | 部分实现 | 通过当前 RT 的中断计数交付给宿主。多条 INTERRUPT 在同一个周期累计，不模拟 ACS 通讯中断配置。 | <code>INTERRUPT; INTERRUPT</code><br><code>STOP</code> | src/runtime.cpp:700 |

### 程序与 Buffer

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| START 指定入口 | 部分实现 | C++ 工程要求目标 Buffer 已编译且允许执行。使用编译行号或标签，实际推进仍由宿主调用目标 Buffer 的 RT。单脚本生成接口不能跨 Buffer。 | <code>! 在 Buffer 0</code><br><code>START 1, Entry</code><br><code>STOP</code><br><code>! 在 Buffer 1 的独立文件</code><br><code>Entry: STOP</code> | src/system.cpp:166 |
| START/s 模拟开关 | 部分实现 | 接受 /s 并从目标脚本起点执行 ACSPL 语句。项目未接入 G-Code 解释或设备模拟。 | <code>START/s 1</code><br><code>STOP</code> | src/system.cpp:168 |
| STOP 带 Buffer 编号与 STOPALL | 部分实现 | C++ 工程中可停止指定目标或结束全部已登记 Buffer，保留编译结果。单脚本生成接口仅能控制自身，不能调度其他编号。 | <code>STOP 1</code><br><code>STOPALL</code> | src/system.cpp:186 |
| PAUSE 与 RESUME | 部分实现 | C++ 工程按目标编号暂停或恢复，宿主仍负责周期调用。生成的独立程序不具备跨 Buffer 调度。 | <code>PAUSE 1</code><br><code>RESUME 1</code><br><code>STOP</code> | src/system.cpp:204 |
| ENABLEON 与 DISABLEON | 部分实现 | C++ 工程接收指定 Buffer 编号，无参时应用于已登记的 Buffer。生成的独立程序仅能切换自身的自动例程。 | <code>DISABLEON (1)</code><br><code>ENABLEON (1)</code><br><code>STOP</code> | src/system.cpp:185 |
| 公共 Buffer 状态与 PST | HRAPL 扩展 | C++ API 提供 not_compiled、compiled、running、suspended 及 PST 位掩码。未加载、未编译或断点挂起状态可周期调用 RT，位置不推进。 | <code>controller.HRAPL_GetStatus(0);</code><br><code>controller.HRAPL_GetProgramState(0);</code><br><code>controller.RT(0);</code> | include/ACSPL.hpp:95 |

### 自定义函数

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| FASTCALL 声明、定义与调用 | 部分实现 | 支持数值标量及同类型标量 REF，支持局部标量、IF、赋值、数值内置或桥接函数和 RET。当前不支持循环、WAIT/TILL、用户函数嵌套调用及结构成员方法。 | <code>INT result</code><br><code>INT FASTCALL Twice(INT x);</code><br><code>result = Twice(3)</code><br><code>STOP</code><br><code>INT FASTCALL Twice(INT x) {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;RET x * 2</code><br><code>}</code> | src/compiler.cpp:1605 |
| INT、REAL、VOID 返回和 RET | 已实现 | FASTCALL 的 INT 返回值转成有符号 32 位，REAL 返回有限双精度，VOID RET 不带值。执行路径不经过 RET 会产生故障。 | <code>REAL result</code><br><code>REAL FASTCALL Average(REAL a, REAL b);</code><br><code>result = Average(1,3)</code><br><code>STOP</code><br><code>REAL FASTCALL Average(REAL a, REAL b) {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;RET (a + b) / 2</code><br><code>}</code> | src/compiler.cpp:1389 |
| REF 引用参数 | 部分实现 | FASTCALL 要求匹配 INT 或 REAL 类型的命名标量。支持实参别名共享，拒绝字面量、数组、字符串和复合变量。 | <code>INT n = 1</code><br><code>VOID FASTCALL Bump(INT REF value);</code><br><code>Bump(n)</code><br><code>STOP</code><br><code>VOID FASTCALL Bump(INT REF value) {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;value = value + 1</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;RET</code><br><code>}</code> | src/compiler.cpp:210 |
| 函数可见性与 D-Buffer 全局函数 | 部分实现 | FASTCALL 在当前 Buffer 内登记并解析，可以前置声明。没有 D-Buffer 全局函数的定义与链接。 | <code>INT result</code><br><code>INT FASTCALL LocalValue(INT x);</code><br><code>result = LocalValue(2)</code><br><code>STOP</code><br><code>INT FASTCALL LocalValue(INT x) {</code><br><code>&nbsp;&nbsp;&nbsp;&nbsp;RET x + 1</code><br><code>}</code> | src/compiler.cpp:1605 |

### 终端、调试与生成代码

| 语法 | 状态 | 用法与限制 | 示例 | 源码 |
| --- | --- | --- | --- | --- |
| 本地 CLI 单步与断点 | HRAPL 扩展 | CLI debug 支持 break、delete、continue、step、where、print 等动作。C++ 接口在首次单步时定位首行，后续暂停状态下的单步请求由下一次 RT 推进一个单元。 | <code>HRAPL_Test debug program.pro</code><br><code>break 3</code><br><code>continue</code><br><code>where</code><br><code>step</code> | src/cli.cpp:103 |
| CLI 检查、解释执行与原生代码 | HRAPL 扩展 | HRAPL_Test check 检查语法。run 解释执行。compile 生成 acspl.cpp / acspl.h 供 C++17 构建。生成上下文各自独立，大部分本地语言行为与解释器一致。 | <code>HRAPL_Test check program.pro</code><br><code>HRAPL_Test run program.pro</code><br><code>HRAPL_Test compile program.pro build/generated</code> | src/native.cpp:724 |
| 跨 Buffer 源码与原生上下文边界 | 部分实现 | 跨 Buffer 指令和共享数据由 C++ 工程提供。原生生成件只包含静态单脚本，为同一脚本创建多个上下文时数据各自独立。 | <code>controller.HRAPL_AddBuffer(0, &quot;first.pro&quot;);</code><br><code>controller.HRAPL_AddBuffer(1, &quot;second.pro&quot;);</code><br><code>controller.HRAPL_CompileProject();</code> | src/native.cpp:572 |
| 宿主编译错误查询 | HRAPL 扩展 | 编译失败后用 HRAPL_GetFault 读取 Buffer、路径、源码行和原因。批量编译在所有编译与链接成功后统一替换旧结果。 | <code>controller.HRAPL_CompileProject();</code><br><code>auto fault = controller.HRAPL_GetFault(0);</code> | src/system.cpp:279 |

## 数值、数组与矩阵函数

语法列中的方括号表示可选参数。示例片段可放入 Buffer 中，以 `STOP` 结束。三角函数以弧度为单位。矩阵的输入、输出尺寸在编译时核对，奇异矩阵或非有限结果会触发运行故障。

### 数值函数

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>ABS(x)</code> | 计算绝对值。 | <code>DISP ABS(-5)</code> | 输出 5。 | src/functions.cpp:16，src/runtime.cpp:246 |
| <code>ACOS(x)</code> | 返回 [0, π] 弧度。输入超出 [-1, 1] 时报运行故障。 | <code>DISP ACOS(0)</code> | 输出 约 1.5708。 | src/functions.cpp:17，src/runtime.cpp:246 |
| <code>ASIN(x)</code> | 返回 [−π/2, π/2] 弧度。输入超出 [-1, 1] 时报运行故障。 | <code>DISP ASIN(1)</code> | 输出 约 1.5708。 | src/functions.cpp:18，src/runtime.cpp:246 |
| <code>ATAN(x)</code> | 返回弧度。 | <code>DISP ATAN(1)</code> | 输出 约 0.785398。 | src/functions.cpp:19，src/runtime.cpp:246 |
| <code>ATAN2(y,x)</code> | 按参数符号确定象限，执行 std::atan2(y,x)，返回弧度。 | <code>DISP ATAN2(1,-1)</code> | 输出 约 2.35619。 | src/functions.cpp:20，src/runtime.cpp:246 |
| <code>CEIL(x)</code> | 向正无穷取整。表达式按实数类型处理。 | <code>DISP CEIL(-1.2)</code> | 输出 -1。 | src/functions.cpp:21，src/runtime.cpp:246 |
| <code>COS(x)</code> | 返回余弦，角度参数为弧度。 | <code>DISP COS(0)</code> | 输出 1。 | src/functions.cpp:22，src/runtime.cpp:246 |
| <code>EXP(x)</code> | 计算 e 的 x 次幂。溢出产生非有限值时触发运行故障。 | <code>DISP EXP(0)</code> | 输出 1。 | src/functions.cpp:23，src/runtime.cpp:246 |
| <code>FLOOR(x)</code> | 向负无穷取整。表达式按实数类型处理。 | <code>DISP FLOOR(-1.2)</code> | 输出 -2。 | src/functions.cpp:24，src/runtime.cpp:246 |
| <code>HYPOT(x,y)</code> | 计算两条直角边对应的斜边长度。 | <code>DISP HYPOT(3,4)</code> | 输出 5。 | src/functions.cpp:25，src/runtime.cpp:246 |
| <code>LDEXP(x,n)</code> | 计算 x × 2^n。n 须在 C++ int 范围内，小数截向零。非有限结果触发故障。 | <code>DISP LDEXP(1.5,3)</code> | 输出 12。 | src/functions.cpp:26，src/runtime.cpp:246 |
| <code>LOG(x)</code> | 计算自然对数。x≤0 时触发运行故障。 | <code>DISP LOG(1)</code> | 输出 0。 | src/functions.cpp:30，src/runtime.cpp:246 |
| <code>LOG10(x)</code> | 计算常用对数。x≤0 时触发运行故障。 | <code>DISP LOG10(1000)</code> | 输出 3。 | src/functions.cpp:31，src/runtime.cpp:246 |
| <code>POW(x,y)</code> | 计算 x 的 y 次幂。结果非有限时触发运行故障。 | <code>DISP POW(2,5)</code> | 输出 32。 | src/functions.cpp:32，src/runtime.cpp:246 |
| <code>ROUND(x)</code> | 舍入至最近整数，恰为半值时远离零。表达式按整数类型处理。 | <code>DISP ROUND(-2.5)</code> | 输出 -3。 | src/functions.cpp:33，src/runtime.cpp:246 |
| <code>SIGN(x)</code> | 按输入为负、零、正返回 −1、0、1。 | <code>DISP SIGN(-9)</code> | 输出 -1。 | src/functions.cpp:35，src/runtime.cpp:246 |
| <code>SIN(x)</code> | 返回正弦，角度参数为弧度。 | <code>DISP SIN(0)</code> | 输出 0。 | src/functions.cpp:36，src/runtime.cpp:246 |
| <code>SQRT(x)</code> | 计算平方根，x<0 时触发运行故障。 | <code>DISP SQRT(81)</code> | 输出 9。 | src/functions.cpp:37，src/runtime.cpp:246 |
| <code>TAN(x)</code> | 返回正切，角度参数为弧度。 | <code>DISP TAN(0.7853981633974483)</code> | 输出 约 1。 | src/functions.cpp:38，src/runtime.cpp:246 |
| <code>SQUARE(x)</code> | 返回 x × x。结果非有限时触发运行故障。 | <code>DISP SQUARE(-4)</code> | 输出 16。 | src/functions.cpp:39 |
| <code>MAX2(a,b)</code> | 返回两个标量中较大的值。 | <code>DISP MAX2(7,3)</code> | 输出 7。 | src/functions.cpp:40 |

### 自有函数示例

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>FUNdemo1()</code> | 返回 10，验证零参数宿主调用。 | <code>DISP FUNdemo1()</code> | 输出 10。 | functions/functions.def:2，functions/host_functions.cpp:10 |
| <code>FUNdemo2(x)</code> | 返回 x × 2，验证单参数宿主调用。 | <code>DISP FUNdemo2(7)</code> | 输出 14。 | functions/functions.def:2，functions/host_functions.cpp:14 |
| <code>FUNdemo3(x,y)</code> | 返回 x − y，验证双参数和嵌套调用。 | <code>DISP FUNdemo3(FUNdemo2(9),FUNdemo1())</code> | 输出 8。 | functions/functions.def:2，functions/host_functions.cpp:18 |

### 数组函数

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>AVG(a)</code> | 对一维或二维数值数组的所有元素取平均值。 | <code>REAL a(3)=(1,2,6)</code><br><code>DISP AVG(a)</code> | 输出 3。 | src/compiler.cpp:138，src/array_operations.hpp:102 |
| <code>COPY(s,d) 或 COPY(s,d,s0,s1,d0,d1) 或 COPY(s,d,sr0,sr1,sc0,sc1,dr0,dr1,dc0,dc1)</code> | 整数组或区域拷贝，范围含首末，二维行优先。指定范围时源和目的维数一致，目的区容量须足够。目的为 INT 时四舍五入。先暂存数据，允许重叠。 | <code>INT s(4)=(10,20,30,40)</code><br><code>INT d(4)=(0,0,0,0)</code><br><code>COPY(s,d,1,2,0,1)</code><br><code>DISP d(0),&quot;,&quot;,d(1)</code> | 输出 20,30，d(2) 和 d(3) 保持 0。 | src/compiler.cpp:150，src/array_operations.hpp:89 |
| <code>DSHIFT(a,value,index)</code> | 仅支持一维 REAL，最多 10,000 元素。返回原首元素，余项左移一格，再写入指定索引。索引范围为 0 到长度减 1，未写尾槽时保留尾槽原值。 | <code>REAL a(3)=(1,2,3)</code><br><code>REAL first</code><br><code>first=DSHIFT(a,9,2)</code><br><code>DISP first,&quot;,&quot;,a(0),&quot;,&quot;,a(1),&quot;,&quot;,a(2)</code> | 输出 1,2,3,9，数组变为 [2,3,9]。 | src/compiler.cpp:184，src/array_operations.hpp:69 |
| <code>FILL(v,a[,i0,i1]) 或 FILL(v,a[,r0,r1[,c0,c1]])</code> | 语句形式。省略范围时填满，二维可只限定行区间或同时限定列。下标从 0 开始，含首末，INT 目的按四舍五入转换。 | <code>INT a(3)</code><br><code>FILL(2.5,a,1,2)</code><br><code>DISP a(0),&quot;,&quot;,a(1),&quot;,&quot;,a(2)</code> | 输出 0,3,3。 | src/compiler.cpp:150，src/array_operations.hpp:76 |
| <code>MAX(a[,i0,i1]) 或 MAX(a[,r0,r1[,c0,c1]])</code> | 返回最大元素。 支持整数组、闭区间或二维矩形。 | <code>REAL a(4)=(10,2,7,4)</code><br><code>DISP MAX(a,1,3)</code> | 输出 7。 | src/compiler.cpp:150，src/array_operations.hpp:106 |
| <code>MAXI(a[,i0,i1]) 或 MAXI(a[,r0,r1[,c0,c1]])</code> | 返回最大元素的原数组索引，二维返回原列索引。并列时取按行优先遇到的第一项。 支持整数组、闭区间或二维矩形。 | <code>REAL a(2)(3)=((2,8,7),(1,9,6))</code><br><code>DISP MAXI(a,0,1,1,2)</code> | 输出 1。 | src/compiler.cpp:150，src/array_operations.hpp:106 |
| <code>MIN(a[,i0,i1]) 或 MIN(a[,r0,r1[,c0,c1]])</code> | 返回最小元素。 支持整数组、闭区间或二维矩形。 | <code>REAL a(4)=(-10,2,7,4)</code><br><code>DISP MIN(a,1,3)</code> | 输出 2。 | src/compiler.cpp:150，src/array_operations.hpp:106 |
| <code>MINI(a[,i0,i1]) 或 MINI(a[,r0,r1[,c0,c1]])</code> | 返回最小元素的原数组索引，二维返回原列索引。并列时取按行优先遇到的第一项。 支持整数组、闭区间或二维矩形。 | <code>REAL a(2)(3)=((0,8,7),(1,9,6))</code><br><code>DISP MINI(a,0,1,1,2)</code> | 输出 2。 | src/compiler.cpp:150，src/array_operations.hpp:106 |
| <code>SIZEOF(a[,dim])</code> | 省略 dim 返回元素总数，dim=1 返回列数，dim=2 返回行数。一维数组为 1 行，其他 dim 值触发运行故障。 | <code>REAL a(2)(3)</code><br><code>DISP SIZEOF(a),&quot;,&quot;,SIZEOF(a,1),&quot;,&quot;,SIZEOF(a,2)</code> | 输出 6,3,2。 | src/compiler.cpp:189，src/array_operations.hpp:63 |

### 矩阵运算

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>MATRIXADD(A,B,C) 或 C = A + B</code> | 矩阵逐元素相加，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXADD(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 6,8,10,12。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXSUB(A,B,C) 或 C = A - B</code> | 矩阵逐元素相减，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXSUB(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 -4,-4,-4,-4。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXMUL(A,B,C) 或 C = A * B</code> | 矩阵乘积。A 的列数等于 B 的行数，C 形状为 A 行数 × B 列数。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMUL(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 19,22,43,50。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXMULSC(A,k,C) 或 C = A * k</code> | 按标量 k 缩放 A，C 与 A 同尺寸。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMULSC(A,3,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 3,6,9,12。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXMULEW(A,B,C) 或 C = A .* B</code> | 对应元素相乘，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMULEW(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 5,12,21,32。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXDIV(A,B,C) 或 C = A / B</code> | 右除，即 A × inv(B)。B 须为匹配的可逆方阵，C 与 A 同尺寸。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((1,0),(0,2))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXDIV(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,1,3,2。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXIDENT(C)</code> | 将方阵 C 就地改写为单位矩阵。 在同一执行单元内完成。 | <code>MATRIX C(2)(2)</code><br><code>MATRIXIDENT(C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,0,0,1。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXTRANS(A,C)</code> | 交换行列，C 形状为 A 列数 × A 行数。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXTRANS(A,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,3,2,4。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>MATRIXINV(A,C)</code> | 计算方阵 A 的逆，C 与 A 同尺寸。奇异矩阵触发运行故障。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((2,0),(0,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXINV(A,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 0.5,0,0,0.25。 | src/compiler.cpp:1278，src/matrix_kernel.inc:80 |
| <code>C = A</code> | 复制同尺寸矩阵。也可用 A + B、A - B、A * B、A * k、A .* B、A / B 的单运算赋值写法。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>C = A</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,2,3,4。 | src/compiler.cpp:1321，src/matrix_kernel.inc:80 |

### 文本输出

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>DISP 项[,项…] 或 DISP &quot;格式模板&quot;, 值[,值…]</code> | 向宿主标准输出写入并刷新。支持 %d/%i/%u/%x/%X/%e/%E/%f/%g/%G/%c/%s、%%、宽度和精度（不超过 1024），以及常用转义。变量字符串中的百分号原样输出。 | <code>DISP &quot;位置 %.2f，状态 %s&quot;, 12.5, &quot;OK&quot;</code> | 输出 位置 12.50，状态 OK，随后换行。 | src/compiler.cpp:1114，src/runtime.cpp:383，src/display_kernel.inc:107 |

### 自定义数值桥接

`functions/functions.def` 注册脚本名、参数个数和 C 链接函数。函数接收连续的 `double` 参数，零参数使用 `nullptr`。编译时检查参数个数，运行时要求结果为有限数。生成的 C++ 会引用同一个桥接符号。

| 宿主函数签名 | 功能 | C++ 调用示例 | 脚本示例 |
|---|---|---|---|
| `double HRAPL_FunDemo1(const double* args) noexcept` | 零参数，返回 10。 | `HRAPL_FunDemo1(nullptr)` | `DISP FUNDEMO1()` |
| `double HRAPL_FunDemo2(const double* args) noexcept` | 读取 `args[0]`，返回其两倍。 | `const double args[] = {7}; HRAPL_FunDemo2(args);` | `DISP FUNDEMO2(7)`，输出 14。 |
| `double HRAPL_FunDemo3(const double* args) noexcept` | 返回 `args[0] - args[1]`。 | `const double args[] = {9,4}; HRAPL_FunDemo3(args);` | `DISP FUNDEMO3(9, 4)`，输出 5。 |
| `double HRAPL_InvokeEnable(const double* args) noexcept` | 取 `args[0]` 为单轴轴号。宿主回调成功时返回 0，失败或非法实参为 NaN。未绑定时调用使能打印入口。 | `const double args[] = {0}; HRAPL_InvokeEnable(args);` | `REAL flag` 后写 `flag = ENABLE(0)`，默认得到 0。 |

以上函数均声明为 `extern "C"`。参见 [宿主桥接声明](../functions/ACSPLHostFunctions.hpp) 和 [函数注册表](../functions/functions.def)。

## 轴控指令和宿主桥接

解释器和生成的 C++ 在执行指令的周期调用同一个宿主函数。当前默认轴控实现打印请求参数。使能、轨迹规划、`/e` 完成等待、`/w` 待启动队列和轴状态由实际宿主处理。绑定单轴 ENABLE 回调后，实际行为取决于该回调。

轴控日志由 `DEBUG_API` 控制，默认值为 1。设为 0 并重新编译可关闭这些默认日志。同步输出耗时计入当前 `RT()`。

### 数值参数接口

普通轴指令使用与 `HRAPL_AxisPTP` 相同的 C 链接签名。

```cpp
extern "C" void HRAPL_AxisPTP(const double* values,
    std::size_t axis_count, std::size_t arg_count,
    std::uint32_t switches) noexcept;
```

- `values` 先存 `axis_count` 个轴号，再放 `arg_count` 个参数。数据在调用期间有效。脚本轴号范围为 0～63。
- 支持 `ALL` 的指令用 `axis_count = 0` 表示全部轴。无轴号 `FCLEAR` 同时携带位 31（`ACSPLAxisSwitchSystem`），表示系统故障。
- `switches` 的位 0～25 依次表示 `/a`～`/z`。位 26（`ACSPLAxisSwitchBptp2`）表示 `BPTP/2`。组合开关支持 `/r/v` 和 `/rv`。
- `SET` 的首个附加参数是 `ACSPLAxisPositionVariable` 的码值，`FPOS=0`、`RPOS=1`、`APOS=2`。第二个参数是位置值。

脚本 `PTP/r/v 2, 7, 20` 传入 `values = {2, 7, 20}`、`axis_count = 1`、`arg_count = 2`。开关掩码置位 17 和 21，表示相对位移和指定速度。指定多个轴时，各目标按轴号列表顺序传递。

| `HRAPLPtpSwitch` | 开关 | 用途 |
|---|---|---|
| `None` | 无 | 使用绝对目标和默认速度。 |
| `WaitForCompletion` | `/e` | 请求宿主等运动结束后继续。 |
| `FinalVelocity` | `/f` | 追加末速度。 |
| `GroupMotionParameters` | `/m` | 请求采用轴组整体运动参数。 |
| `StartDelay` | `/q` | 追加运动启动延时，原厂单位为微秒。 |
| `Relative` | `/r` | 目标按相对位移解释。 |
| `VelocityOverride` | `/v` | 追加本次速度。 |
| `WaitForGo` | `/w` | 请求等待 `GO` 启动。 |
| `LocalCoordinates` | `/z` | 请求按局部坐标系解释目标。 |

`constexpr bool HRAPL_HasPtpSwitch(std::uint32_t switches, HRAPLPtpSwitch option) noexcept` 检查掩码是否包含选定开关。传 `None` 时检查整个掩码是否为 0。

```cpp
#include "ACSPLHostFunctions.hpp"

void HRAPL_PtpBridgeExample() {
    const double values[] = {2, 7, 20};
    const auto switches = static_cast<std::uint32_t>(HRAPLPtpSwitch::Relative)
        | static_cast<std::uint32_t>(HRAPLPtpSwitch::VelocityOverride);
    if (HRAPL_HasPtpSwitch(switches, HRAPLPtpSwitch::Relative))
        HRAPL_AxisPTP(values, 1, 2, switches);
}
```

### 公式与数组接口

| 接口签名 | 参数 | 脚本触发示例 |
|---|---|---|
| `void HRAPL_AxisConnect(std::uint32_t axis, const char* formula, std::size_t size) noexcept` | 轴号、公式文本及字节数。编译时校验表达式，运行时传给宿主。 | `CONNECT RPOS(0) = 2 * APOS(1)` |
| `void HRAPL_AxisMaster(std::uint32_t axis, const char* formula, std::size_t size) noexcept` | 从轴号、跟随公式及字节数。 | `MASTER MPOS(0) = 5 * RVEL(1)` |
| `void HRAPL_AxisMPoint(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns, std::size_t used_rows, std::size_t points) noexcept` | 轴号、数组名、行优先只读数据、声明行列数、本次行数和点数。行跨度为 `columns`。 | 先声明二维 REAL 数组 `pathData`，再写 `MPOINT (0,1), pathData, 3`。 |
| `void HRAPL_AxisProjection(const double* axes, std::size_t axis_count, const char* name, const double* data, std::size_t rows, std::size_t columns) noexcept` | 指定轴和投影矩阵的名称、只读数据及尺寸。每轴一行，每行两列。 | 先声明 `MATRIX plane(2)(2)`，再写 `PROJECTION (0,1), plane`。 |

以上函数同样使用 C 链接。公式、数组和名称指针在回调期间有效。参见 [接口声明](../functions/ACSPLHostFunctions.hpp) 和 [默认实现](../functions/host_functions.cpp)。

### 完整轴控脚本

```text
AXISDEF Feed = 0
INT count
REAL feedback, travel
feedback = FPOS(Feed)
travel = ABS(-7)
IF count = 0
    ENABLE Feed
    PTP/r/v Feed, travel, 20
    count++
END
STOP
```

默认轴反馈为 0。该脚本会提交 0 号轴使能，以及相对位移 7、速度 20 的 PTP 请求。

### 轴控指令目录

每行示例触发对应桥接。参数列列出该写法传给宿主的关键信息。带 `axes` 的指令可用单轴、括号轴列表或一维 INT 轴号数组，允许的轴数和开关由具体指令限制。

#### 使能、状态与运动

| 指令 | 宿主入口 | 写法 | 用法与限制 | 脚本示例 | 传入参数 |
| --- | --- | --- | --- | --- | --- |
| <code>ENABLE</code> | <code>HRAPL_AxisEnable</code> | <code>ENABLE axes &#124; ENABLE ALL</code> | 使能指定轴或全部轴。恰好一个轴时经过 HRAPL_InvokeEnable，可调用已绑定的单轴宿主回调。 | <code>ENABLE (0,1)</code> | axes=[0,1]，无附加参数 |
| <code>DISABLE</code> | <code>HRAPL_AxisDisable</code> | <code>DISABLE axes[, reason] &#124; DISABLE ALL[, reason] &#124; DISABLEALL[, reason]</code> | 请求去使能，附加参数为可选原因码。 | <code>DISABLE (0,1), 6100</code> | axes=[0,1]，reason=6100 |
| <code>FCLEAR</code> | <code>HRAPL_AxisFClear</code> | <code>FCLEAR [axes &#124; ALL]</code> | 请求清除轴故障。省略轴号时通过位 31 请求清除系统故障，ALL 表示全部轴。 | <code>FCLEAR 0</code> | axes=[0]。另可用 FCLEAR 或 FCLEAR ALL |
| <code>SS1RESET</code> | <code>HRAPL_AxisSS1Reset</code> | <code>SS1RESET[/f] axis</code> | 请求清除指定单元最近一次 SS1-t A/B 通道诊断时间。/f 通过开关位传递。 | <code>SS1RESET/f 0</code> | axes=[0]，/f |
| <code>SET</code> | <code>HRAPL_AxisSet</code> | <code>SET FPOS(axis) = val &#124; SET RPOS(axis) = val &#124; SET APOS(axis) = val</code> | 设置位置引用。第一个参数是 FPOS/RPOS/APOS 选择码 0/1/2，第二个参数是位置值。 | <code>SET FPOS(0) = 12.5</code> | axes=[0]，args=[0,12.5] |
| <code>HALT</code> | <code>HRAPL_AxisHalt</code> | <code>HALT[/e] axes[, reason] &#124; HALTALL[, reason]</code> | 请求正常减速停止及清队列。可附原因，/e 交给宿主。 | <code>HALT/e (0,1)</code> | axes=[0,1]，/e |
| <code>KILL</code> | <code>HRAPL_AxisKill</code> | <code>KILL[/e] axes[, reason] &#124; KILLALL[, reason]</code> | 请求按快速减速规则停轴，可附原因或 /e。 | <code>KILL 0, 6100</code> | axes=[0]，reason=6100 |
| <code>HOME</code> | <code>HRAPL_AxisHome</code> | <code>HOME[/e] axis[, method, velocity, …]</code> | 请求单轴回零。基础形式最多接收 10 个附加数值，/e 可加第 11 个超时参数。 | <code>HOME/e 0, 34</code> | axes=[0]，method=34，/e |
| <code>GO</code> | <code>HRAPL_AxisGo</code> | <code>GO axes &#124; GO ALL</code> | 请求启动由 /w 延后的运动。无附加参数。 | <code>GO 2</code> | axes=[2] |
| <code>PTP</code> | <code>HRAPL_AxisPTP</code> | <code>PTP[/e/f/m/q/r/v/w/z] axes, target₁[, target₂ …][, speed][, end_speed][, delay]</code> | 每轴一个目标。/r 表示相对位移，目标后按 /v、/f、/q 顺序附加参数。单轴 PTP 同时返回 TickResult.move。同一执行单元最多一条 PTP。 | <code>PTP/r/v 2, 7, 20</code> | axis=2，relative=true，target=7，velocity=20 |
| <code>JOG</code> | <code>HRAPL_AxisJog</code> | <code>JOG[/v/w] axes[, velocity][, signs]</code> | 请求点动。指定方向时每轴一个符号，回调分别收到 −1 或 +1。 | <code>JOG/v (0,1), 6, -+</code> | axes=[0,1]，args=[6,-1,1] |
| <code>BREAK</code> | <code>HRAPL_AxisBreak</code> | <code>BREAK axes</code> | 请求结束当前项并切换到队列下一项。 | <code>BREAK 0</code> | axes=[0] |
| <code>COMMUT</code> | <code>HRAPL_AxisCommut</code> | <code>COMMUT axis[, current][, settle][, slope][, delay]</code> | 请求单轴换相，最多四个附加数值。 | <code>COMMUT 0</code> | axes=[0]，使用宿主默认参数 |
| <code>BPTP</code> | <code>HRAPL_AxisBPTP</code> | <code>BPTP[/d/e/f/m/q/r/t/v/w/z/2] axes, target…[, 参数…]</code> | 提交 MotionBoost 定位参数。/2 仅限至多两轴且不能与 /m 并用。/d 与 /t 互斥。 | <code>BPTP/2 (0,1), 1, 2</code> | axes=[0,1]，target=[1,2]，/2 |
| <code>SLAVE</code> | <code>HRAPL_AxisSlave</code> | <code>SLAVE[/p/t/w] axis[, low, high]</code> | 提交单轴主从运动，/t 要求上下边界，/p 为位置锁定。 | <code>SLAVE/pt 0, -500, 500</code> | axes=[0]，boundaries=[-500,500] |
| <code>TRACK</code> | <code>HRAPL_AxisTrack</code> | <code>TRACK[/q/w] axis[, delay]</code> | 提交单轴目标跟踪运动。/q 时附启动延时，TPOS 可单独写入。 | <code>TRACK/w 0</code> | axes=[0]，/w |
| <code>TPOS</code> | <code>HRAPL_AxisWriteTPOS</code> | <code>TPOS(axis) = target &#124; TPOS0 = target</code> | 提交跟踪目标位置。读操作 TPOS(0) 对应另一个桥接函数。 | <code>TPOS(0) = 100</code> | axes=[0]，target=100 |
| <code>SMOVE</code> | <code>HRAPL_AxisSMove</code> | <code>SMOVE[/v/z] axes, target…[, velocity]</code> | 提交 2 或 3 个笛卡尔轴的平滑点移动。 | <code>SMOVE (0,1), 10, 20</code> | axes=[0,1]，target=[10,20] |
| <code>SPTP</code> | <code>HRAPL_AxisSPTP</code> | <code>SPTP[/e/v/w/z] axes, target…[, velocity]</code> | 提交四阶曲线定位请求。每轴一个目标，/v 附一个速度。 | <code>SPTP/v (0,1), 100, 200, 20</code> | axes=[0,1]，target=[100,200]，velocity=20 |

#### 多轴与坐标

| 指令 | 宿主入口 | 写法 | 用法与限制 | 脚本示例 | 传入参数 |
| --- | --- | --- | --- | --- | --- |
| <code>CSCREATE</code> | <code>HRAPL_AxisCSCreate</code> | <code>CSCREATE[/r] axes, translation…[, rotation…]</code> | 请求建立局部坐标系。两轴接收两坐标及可选角度。三轴接收三坐标，可附旋转轴和角度。 | <code>CSCREATE (0,1), 10, 20, 0.1</code> | axes=[0,1]，平移 [10,20]，旋转角 0.1 |
| <code>CSDESTROY</code> | <code>HRAPL_AxisCSDestroy</code> | <code>CSDESTROY axes[, restore]</code> | 请求删除局部坐标系，可传位置恢复标志。 | <code>CSDESTROY (0,1), 1</code> | axes=[0,1]，restore=1 |
| <code>DEPENDS</code> | <code>HRAPL_AxisDepends</code> | <code>DEPENDS physical_axis, axes</code> | 声明物理轴与逻辑轴的依赖关系。回调轴列表的第一项是物理轴。 | <code>DEPENDS 0, (1,2)</code> | axes=[0,1,2] |
| <code>FOLLOW</code> | <code>HRAPL_AxisFollow</code> | <code>FOLLOW axis</code> | 请求单轴使用对齐的反馈位置跟随模式。 | <code>FOLLOW 1</code> | axes=[1] |
| <code>GROUP</code> | <code>HRAPL_AxisGroup</code> | <code>GROUP axes</code> | 请求定义协同多轴组，HRAPL 至少接收两个轴。 | <code>GROUP (0,1)</code> | axes=[0,1] |
| <code>SAFETYGROUP</code> | <code>HRAPL_AxisSafetyGroup</code> | <code>SAFETYGROUP axes</code> | 传递安全组设置或解除请求。 | <code>SAFETYGROUP (0,1)</code> | axes=[0,1] |
| <code>SPLIT</code> | <code>HRAPL_AxisSplit</code> | <code>SPLIT axes &#124; SPLIT ALL &#124; SPLITALL</code> | 请求解散指定轴组或全部轴组。 | <code>SPLIT ALL</code> | axis_count=0，表示 ALL |
| <code>UNFOLLOW</code> | <code>HRAPL_AxisUnfollow</code> | <code>UNFOLLOW axis</code> | 请求关闭单轴反馈对齐跟随模式。 | <code>UNFOLLOW 1</code> | axes=[1] |
| <code>CONNECT</code> | <code>HRAPL_AxisConnect</code> | <code>CONNECT RPOS(axis) = expression</code> | 编译校验表达式。运行时把轴号与公式原文交给宿主。 | <code>CONNECT RPOS(0) = 2 * APOS(1)</code> | axis=0，formula=2 * APOS(1) |
| <code>MASTER</code> | <code>HRAPL_AxisMaster</code> | <code>MASTER MPOS(axis) = expression</code> | 提交从轴及主从公式文本，计算与状态由宿主处理。 | <code>MASTER MPOS(0) = 5 * RVEL(1)</code> | axis=0，formula=5 * RVEL(1) |

#### 分段与轨迹

| 指令 | 宿主入口 | 写法 | 用法与限制 | 脚本示例 | 传入参数 |
| --- | --- | --- | --- | --- | --- |
| <code>ARC1</code> | <code>HRAPL_AxisArc1</code> | <code>ARC1[/a/b/d/f/m/p/s/t/v] axes, center₁, center₂, target…, sign[, 参数…]</code> | 用圆心、终点和方向提交圆弧段。方向 +/− 转为 +1/−1。数值参数按分段模式和选项检查个数。 | <code>ARC1 (0,1), 0, 0, 10, 10, +</code> | center=[0,0]，target=[10,10]，direction=+1 |
| <code>ARC2</code> | <code>HRAPL_AxisArc2</code> | <code>ARC2[/a/b/d/f/m/p/s/t/v] axes, center₁, center₂, angle[, 参数…]</code> | 用圆心和旋转角提交圆弧段。可按分段形式携带更多轴的目标和选项值。 | <code>ARC2 (0,1), 0, 0, 1.57</code> | center=[0,0]，angle=1.57 |
| <code>BSEG</code> | <code>HRAPL_AxisBSeg</code> | <code>BSEG[/q/r/w/z] axes, x, y[, delay], segment_time, acceleration_time, jerk_time[, dwell_time]</code> | 提交混合分段运动起点和时序参数。/q 时增加启动延时。 | <code>BSEG (0,1), 0, 0, 10, 5, 5</code> | axes=[0,1]，args=[0,0,10,5,5] |
| <code>ENDS</code> | <code>HRAPL_AxisEnds</code> | <code>ENDS axes</code> | 提交当前多点或分段轨迹结束请求。 | <code>ENDS (0,1)</code> | axes=[0,1] |
| <code>LINE</code> | <code>HRAPL_AxisLine</code> | <code>LINE[/a/b/d/f/m/p/s/t/v] axes, target…[, 参数…]</code> | 提交直线段终点和选项所需的数值参数。 | <code>LINE (0,1), 10, 20</code> | axes=[0,1]，target=[10,20] |
| <code>MPTP</code> | <code>HRAPL_AxisMPTP</code> | <code>MPTP[/c/q/r/v/w/z] axes[, dwell][, delay]</code> | 提交多点 PTP 序列起始请求，配合 POINT 或 MPOINT 和 ENDS。 | <code>MPTP (0,1)</code> | axes=[0,1]，无附加参数 |
| <code>MSEG</code> | <code>HRAPL_AxisMSeg</code> | <code>MSEG[/c/v/w] axes, x, y</code> | 提交多段运动初始位置，配合 LINE、ARC1、ARC2 和 ENDS。 | <code>MSEG (0,1), 0, 0</code> | axes=[0,1]，起点 [0,0] |
| <code>PATH</code> | <code>HRAPL_AxisPath</code> | <code>PATH[/c/q/r/t/w] axes[, time_interval][, delay]</code> | 提交指定点间隔的轨迹起始请求。/t 时按点携带间隔，/q 携带启动延时。 | <code>PATH (0,1), 1</code> | axes=[0,1]，interval=1 |
| <code>POINT</code> | <code>HRAPL_AxisPoint</code> | <code>POINT axes, target…[, 参数…]</code> | 提交轨迹点。最少每轴一个坐标，额外数值由对应运动形式解释。 | <code>POINT (0,1), 10, 20</code> | axes=[0,1]，target=[10,20] |
| <code>PVSPLINE</code> | <code>HRAPL_AxisPVSpline</code> | <code>PVSPLINE[/c/q/r/t/w] axes[, time_interval][, delay]</code> | 提交位置速度样条起始请求。/t 或 /q 改变附加参数个数。 | <code>PVSPLINE (0,1), 10</code> | axes=[0,1]，interval=10 |
| <code>STOPPER</code> | <code>HRAPL_AxisStopper</code> | <code>STOPPER axes</code> | 提交分段运动减速并停在段末的请求。 | <code>STOPPER (0,1)</code> | axes=[0,1] |
| <code>XSEG</code> | <code>HRAPL_AxisXSeg</code> | <code>XSEG[/a/b/d/f/g/h/j/l/m/q/r/s/u/v/w/y/z] axes, initial…[, 数值参数…]</code> | 接收 2–6 轴，/z 仅 2 轴。当前支持数值选项及可选缓冲告警余量，段缓冲数组参数留空。 | <code>XSEG/v (0,1), 0, 0, 10</code> | axes=[0,1]，起点 [0,0]，velocity=10 |
| <code>NURBS</code> | <code>HRAPL_AxisNURBS</code> | <code>NURBS[/a/l/q/v/w] axes[, 数值参数…]</code> | 提交 NURBS 曲线起始选项。/v、/a、/l、/q 分别增加数值参数。 | <code>NURBS/v (0,1), 10</code> | axes=[0,1]，velocity=10 |
| <code>NPOINT</code> | <code>HRAPL_AxisNPoint</code> | <code>NPOINT[/c/d/f/k/p/v/w] axes, coordinates…[, 参数…]</code> | 提交 NURBS 控制点。可附速度、节点、权重等选项值。 | <code>NPOINT (0,1), 10, 20</code> | axes=[0,1]，point=[10,20] |
| <code>SPATH</code> | <code>HRAPL_AxisSPath</code> | <code>SPATH[/a/g/l/q/v/w] axes, initial…[, 数值参数…]</code> | 提交样条路径的初始坐标和已解析的数值选项。 | <code>SPATH (0,1), 0, 0</code> | axes=[0,1]，起点 [0,0] |
| <code>SEGMENT</code> | <code>HRAPL_AxisSegment</code> | <code>SEGMENT[/c/f/p/v] axes, coordinates…[, 参数…]</code> | 提交样条段终点和选项值。 | <code>SEGMENT (0,1), 10, 20</code> | axes=[0,1]，终点 [10,20] |
| <code>MPOINT</code> | <code>HRAPL_AxisMPoint</code> | <code>MPOINT axes, array, points &#124; MPOINT axes, array(rows, points)</code> | 提交已声明的 REAL 数组或 MATRIX 只读视图。接收轴号、行列布局、本次行数和点数。 | <code>REAL pathData(2)(3) = ((10,20,30),(40,50,60))</code><br><code>MPOINT (0,1), pathData, 3</code> | shape=[2,3]，used=[2,3]，行跨度 3 |
| <code>PROJECTION</code> | <code>HRAPL_AxisProjection</code> | <code>PROJECTION axes, matrix</code> | 提交投影矩阵的只读视图。矩阵每轴一行、恰好两列。 | <code>MATRIX plane(2)(2) = ((1,0),(0,1))</code><br><code>PROJECTION (0,1), plane</code> | axes=[0,1]，shape=[2,2] |

## 轴变量和系统时间

轴变量桥接均为 `extern "C" double 函数名(const double* args) noexcept`。调用者传一个非空数组，轴号在 `args[0]`。有效轴号默认读 0，非法轴号返回 NaN。对轴状态字可用 `AST(0).#MOVE`、`MST(0).#ENABLED` 等写法。

| 变量 | 宿主入口 | 作用与当前值 | 示例 |
| --- | --- | --- | --- |
| <code>AST</code> | <code>HRAPL_AxisReadAST</code> | 轴运动和任务状态位。常用 #MOVE 运动中、#ACC 加速中、#DC 采集、#HOLD 保持、#INHOMING 回零中。 HRAPL 以 INT 语义读取。有效轴默认返回 0。 | <code>INT moving</code><br><code>moving = AST(0).#MOVE</code> |
| <code>MST</code> | <code>HRAPL_AxisReadMST</code> | 电机状态位，包括 #ENABLED 使能、#OPEN 开环、#INPOS 到位、#MOVE 运动、#ACC 加速、#INTARGA/B/C 进入目标窗口。 HRAPL 以 INT 语义读取。有效轴默认返回 0。 | <code>INT enabled</code><br><code>enabled = MST(0).#ENABLED</code> |
| <code>FAULT</code> | <code>HRAPL_AxisReadFault</code> | 逐轴故障位掩码。示例包括 #RL/#LL 硬限位、#HOT 过热、#PE 位置误差、#CPE 关键位置误差。 HRAPL 以 INT 语义读取。有效轴默认返回 0。 | <code>INT value</code><br><code>value = FAULT(0)</code> |
| <code>MERR</code> | <code>HRAPL_AxisReadMERR</code> | 各轴最近一次运动终止原因的错误码。 HRAPL 以 INT 语义读取。有效轴默认返回 0。 | <code>INT value</code><br><code>value = MERR(0)</code> |
| <code>FPOS</code> | <code>HRAPL_AxisReadFPOS</code> | 主反馈位置，按配置的用户位置单位读取。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = FPOS(0)</code> |
| <code>RPOS</code> | <code>HRAPL_AxisReadRPOS</code> | 按 CONNECT 关系更新的电机参考位置。禁用时等于 FPOS。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = RPOS(0)</code> |
| <code>APOS</code> | <code>HRAPL_AxisReadAPOS</code> | 轴层当前参考位置，按用户位置单位表示。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = APOS(0)</code> |
| <code>TPOS</code> | <code>HRAPL_AxisReadTPOS</code> | TRACK 运动可继续更新的目标位置。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = TPOS(0)</code> |
| <code>FVEL</code> | <code>HRAPL_AxisReadFVEL</code> | 主反馈实测的轴速度。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = FVEL(0)</code> |
| <code>PE</code> | <code>HRAPL_AxisReadPE</code> | 当前位置误差 RPOS−FPOS，电机使能时有效。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = PE(0)</code> |
| <code>RVEL</code> | <code>HRAPL_AxisReadRVEL</code> | 当前电机参考速度。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = RVEL(0)</code> |
| <code>MARK</code> | <code>HRAPL_AxisReadMark</code> | 最近捕获的第一路 MARK 位置，与 IST.#MARK 配合。 HRAPL 以 REAL 语义读取。有效轴默认返回 0。 | <code>REAL value</code><br><code>value = MARK(0)</code> |
| <code>TIME</code> |  | 用宿主单调时钟提供经过的毫秒数。同一 RT 内重复读取使用同一个采样。 | <code>REAL now_ms</code><br><code>now_ms = TIME</code> |

## ACSPL+ 迁移差异

下表列出从原厂工程迁移时需单独核对的语法。逐项函数和轴指令状态见随附的对照工作簿。

| 原厂项目 | HRAPL 当前范围 | 原厂手册 |
| --- | --- | --- |
| D-Buffer 公共声明区 | 编译器按每个 Buffer 的符号表解析，C++ 工程链接同名 GLOBAL 数据。没有 D-Buffer 定义、查找或持久化流程。 | ACSPL+ Programmer’s Guide v3.14 §3.3.1，p.55 |
| 终端持久全局变量 | 没有通信终端的在线声明和独立变量寿命管理。 | ACSPL+ Programmer’s Guide v3.14 §3.3.2，p.56 |
| STATIC 持久存储 | 编译器明确拒绝该修饰，因为工程没有 D-Buffer 或控制器持久存储。 | ACSPL+ Commands & Variables Reference Guide v3.14 §3.19.7，p.573 |
| STRUCT 成员函数与整结构传递 | 编译器支持字段与索引的静态布局，不解析成员方法、结构体构造函数或整个结构体的引用形参。 | ACSPL+ Programmer’s Guide v3.14 §3.5.4.3–3.5.5，pp.62–63 |
| 系统字符串 SN、PN、VR | 本工程实现用户 STRING 数据，未提供这三项控制器元数据。 | ACSPL+ Programmer’s Guide v3.14 §3.2.8.3，p.54 |
| 普通跨周期脚本函数 | 当前编译器支持显式 FASTCALL，普通跨周期函数签名和定义没有实现。标签 CALL 子程序另有语法。 | ACSPL+ Programmer’s Guide v3.14 §3.8.2，p.68 |
| 数组与复合形参 | 脚本 FASTCALL 形参限数值标量及数值标量引用。 | ACSPL+ Programmer’s Guide v3.14 §3.8.3.3–3.8.3.4，p.71 |
| 原厂通信终端编译与执行 | HRAPL 有对应 C++ 入口和本地 CLI，脚本及 CLI 不解析 ACS 通信终端协议。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.6.1–6.3.6.2，p.924 |
| 原厂通信终端暂停、停止、取消编译 | 宿主提供对应 C++ 方法，脚本也可选用支持的 Buffer 指令。没有 # 终端协议。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.6.3–6.3.6.4，p.925 |
| 原厂通信终端单步、调试与断点 | C++ 方法及本地 debug 命令实现对应操作，原厂 # 终端指令没有接收入口。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.7，p.927 |
| 原厂终端变量查询 | 可以用 CLI debug 的 print 和 vars 或读取公开宿主变量与状态接口，没有 ? 查询协议。 | ACSPL+ Programmer’s Guide v3.14 §3.6.1，p.64 |

原厂运动选项中的段缓冲数组、LINE 与 ARC 的 `/o` 数组绑定，以及 `IMM`、`SAFETYCONF`、`ENCINIT`、`ENCREAD` 等入口当前未实现。应用采用 C++ 类接口时可用 `HRAPL_GetProgramState(id)` 查询 PST 位。脚本中没有 `PST(id)` 系统数组。单脚本原生上下文中的 `GLOBAL` 存储与 C++ 项目内跨 Buffer 共享语义不同。

参考资料为《ACSPL+ Commands & Variables Reference Guide》v3.14 和《ACSPL+ Programmer’s Guide》v3.14。源码位置用于定位当前实现，章节和页码用于对照原厂行为。
