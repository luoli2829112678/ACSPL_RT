# HRAPL 使用手册

更新于 2026-12-16。适用于本工程的 C++17 解释器和单脚本原生代码生成器。

HRAPL 提供 C++ Buffer 调度、脚本解释执行、原生 C++ 生成和轴控宿主桥接。本文中的 ACSPL+ 指 ACS Motion Control 的原厂语言 v3.14。示例按所在章节使用，完整脚本以 `STOP` 结束。

## 目录

- [快速验证](#快速验证)
- [宿主接口](#宿主接口)
- [公共声明和跨周期调用](#公共声明和跨周期调用)
- [脚本语法](#脚本语法)
- [数值、数组与矩阵函数](#数值数组与矩阵函数)
- [轴控指令和宿主桥接](#轴控指令和宿主桥接)
- [轴变量和系统时间](#轴变量和系统时间)
- [系统变量读写](#系统变量读写)
- [ACSPL+ 迁移差异](#migration)

## 快速验证

从项目根目录执行。多配置生成器在可执行文件路径中加上 `Release/`。Windows 的可执行文件带 `.exe` 后缀。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./build/HRAPL_Test check examples/axis_motion.pro
./build/HRAPL_Test
```

工程只附带一个可运行示例。[main.cpp](../examples/main.cpp) 在无参数启动时加载 [axis_motion.pro](../examples/axis_motion.pro)。终端会逐周期打印源码行号、耗时和变量 `aaa`，并显示 ENABLE、PTP 和 SPTP 请求。脚本执行到 STOP 后，程序正常退出。CTest 的唯一用例 `HRAPL_Demo` 直接运行这个示例。

设备桥接默认只打印请求，无法驱动电机或读到真实电平。手册中其余脚本按需自行保存。多 Buffer 示例见[公共声明和跨周期调用](#公共声明和跨周期调用)，单独运行两次 CLI 不共享数据。

## 宿主接口

应用包含 `include/ACSPL.hpp`，并通过 `target_link_libraries(my_app PRIVATE ACSPL::ACSPL)` 链接 HRAPL 静态库。宿主串行调用同一个 `ACSPL` 对象，在每个调度周期更新输入、调用一次 `RT()`，再按编号读取各 Buffer 的状态。一个对象可以管理多个 Buffer，各 Buffer 的局部变量、执行位置和调试状态独立。

`include/ACSPL.hpp` 提供针对单个、勾选多个或全部 Buffer 的控制命令，以及统一的系统周期接口 `RT()` 和宿主回调设置函数。生成的 `acspl.h` 提供另外 2 个 C 入口。`functions/ACSPLHostFunctions.hpp` 单独声明 82 个 C 链接桥接函数，供脚本执行器与数值、轴控宿主实现对接。

### 单个、勾选多个和全部

对应 SPiiPlus MMI Application Studio v3.14 第 4.3.2.5、4.3.4、4.3.5 和 4.3.8 节。编辑器操作一个 Buffer，Program Manager 通过 Select 列勾选一组。HRAPL 的 `BufferIds` 是 `std::vector<BufferId>`。每次调用只使用当次传入的编号，不记住上一次的选择。D-Buffer 只提供公共声明，不加入列表。

| 操作 | 单个 | 勾选 1 和 3 | 全部 |
|---|---|---|---|
| 编译 | `HRAPL_CompileBuffer(1)` | `HRAPL_CompileProject({1, 3})` | `HRAPL_CompileProject()` |
| 启动 | `HRAPL_StartBuffer(1)` | `HRAPL_StartProject({1, 3})` | `HRAPL_StartProject()` |
| 调试 | `HRAPL_DebugBuffer(1)` | `HRAPL_DebugProject({1, 3})` | `HRAPL_DebugProject()` |
| 单步 | `HRAPL_StepBuffer(1)` | `HRAPL_StepProject({1, 3})` | `HRAPL_StepProject()` |
| 暂停 | `HRAPL_PauseBuffer(1)` | `HRAPL_PauseProject({1, 3})` | `HRAPL_PauseProject()` |
| 恢复 | `HRAPL_ResumeBuffer(1)` | `HRAPL_ResumeProject({1, 3})` | `HRAPL_ResumeProject()` |
| 停止 | `HRAPL_StopBuffer(1)` | `HRAPL_StopProject({1, 3})` | `HRAPL_StopProject()` |

**空列表表示全部**　七个 `Project` 方法都使用默认参数 `const BufferIds& ids = {}`。省略参数、传入 `{}` 或空的 `BufferIds` 变量均操作全部已注册的普通 Buffer。例如 `HRAPL_StepProject()` 和 `HRAPL_StepProject({})` 均向所有 Buffer 申请单步。

如果界面的按钮只允许操作勾选项，未勾选时应直接返回，避免误操作整个工程。若希望空列表执行全部，编译后应遍历宿主登记的全部编号检查 `HRAPL_GetFault(id)`，不能只遍历空列表。

**编号规则**　勾选列表可以不连续，重复编号只处理一次。编译时未知编号由 `HRAPL_GetFault(id)` 报告，其他批量运行控制遇到未知编号会在改变状态前抛出 `std::out_of_range`。

**勾选与系统周期**　勾选范围只决定控制命令作用于哪些 Buffer。`RT()` 不接收编号，每周期更新所有已注册普通 Buffer 的状态。例如 0 号正在运行，用户勾选 1、3 号调试启动。即使 1 号命中断点，0、3 号仍可继续执行。

```cpp
const ACSPL::BufferIds selected{1, 3};  // 来自界面，已注册这两个编号
if (selected.empty()) return;         // 这个按钮只处理勾选项
controller.HRAPL_CompileProject(selected);
for (auto id : selected) {
    if (!controller.HRAPL_GetFault(id).empty()) return; // 在启动回调中报告错误并返回
}
controller.HRAPL_SetBreakpoint(1, 4);   // 只在 1 号脚本第 4 行设断点
controller.HRAPL_DebugProject(selected);
```

```cpp
// 每个系统周期只调用一次，即使当前没有程序运行
const auto& statuses = controller.RT();
for (const auto& [id, status] : statuses) {
    if (status == ACSPL::Status::suspended) {
        const auto line = controller.HRAPL_GetBreakpointPosition(id);
        // line 有值时，id 对应的 Buffer 命中了该行断点
    }
}
```

### 对象与编译

下表中的 `BufferId` 是 `unsigned`。`Clock` 是 `std::uint64_t (*)()`，回调返回单调纳秒时间。示例假设已有一个名为 `controller` 的 `ACSPL` 对象，Buffer 编号为 `id`。

| 接口签名 | 用法与条件 |
|---|---|
| `ACSPL();` | `ACSPL controller;` 创建空控制器。仅构造时词法单元上限为 512，`TIME` 的时钟起点设为构造时刻。 |
| `~ACSPL();` | 离开作用域时释放所有 Buffer、编译结果和存储。销毁前结束宿主对该对象的周期调用。 |
| `ACSPL(const ACSPL&) = delete;` | 对象禁止复制构造。把 `ACSPL&` 交给需要访问同一个控制器的代码。 |
| `ACSPL& operator=(const ACSPL&) = delete;` | 对象禁止复制赋值。各控制器由宿主分别创建和管理。 |
| `void HRAPL_Initialize(std::size_t max_line_tokens = 128, Clock clock = nullptr);` | `controller.HRAPL_Initialize(640);` 清空全部 Buffer 和诊断，设置普通单行或整个 `BLOCK` 的词法单元上限，并重置 `TIME` 的起点。上限必须大于 0。时钟为空时使用主机单调时钟。 |
| `void HRAPL_AddBuffer(BufferId id, const std::string& path);` | `controller.HRAPL_AddBuffer(id, "host-demo.pro");` 从 UTF-8 路径读取源码快照，注册为 `not_compiled`。重号或文件读取失败会抛出异常，读取失败时注册表保持原样。脚本编辑后需要重新载入快照。 |
| `void HRAPL_AddDBuffer(const std::string& path);` | `controller.HRAPL_AddDBuffer("shared.dbuf");` 在首次编译之前加载一份 UTF-8 文件快照。D-Buffer 没有编号，不参与周期调度。重复加载、已有编译结果或读取失败时抛出异常。语法错误通过后续编译的 HRAPL_GetFault 查询。 |
| `void HRAPL_DeclareGlobal(const std::string& declaration);` | `controller.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");` 登记一行全局变量声明，模拟终端持久变量。登记时检查声明，错误抛出异常。后续编译生效，已有 Buffer 需重新编译。 |
| `void HRAPL_CompileBuffer(BufferId id);` | `controller.HRAPL_CompileBuffer(1);` 仅编译已停止的 1 号，其他 Buffer 可继续运行。 |
| `void HRAPL_CompileProject(const BufferIds& ids = {});` | `controller.HRAPL_CompileProject({1, 3});` 编译 1、3 号。`controller.HRAPL_CompileProject();` 编译全部。目标须停止，挂起时不可编译。链接公共声明并核对未选项的 GLOBAL。全部成功才替换所选结果并初始化局部变量。失败保留原状态和变量，逐个检查目标编号。 |

### 运行、单步与断点

| 接口签名 | 用法与条件 |
|---|---|
| `void HRAPL_StartBuffer(BufferId id);` | `controller.HRAPL_StartBuffer(1);` 停止时从首个执行单元启动，挂起时从原位置继续。按需编译该编号。 |
| `void HRAPL_DebugBuffer(BufferId id);` | `controller.HRAPL_DebugBuffer(1);` 启用 1 号断点并启动或继续。 |
| `void HRAPL_StepBuffer(BufferId id);` | `controller.HRAPL_StepBuffer(1);` 停止时定位首行并挂起，挂起时请求下一轮执行一个周期，随后再次挂起或结束。等待期间可继续单步。 |
| `void HRAPL_PauseBuffer(BufferId id);` | `controller.HRAPL_PauseBuffer(1);` 挂起运行中的 1 号，保留执行位置和等待。 |
| `void HRAPL_ResumeBuffer(BufferId id);` | `controller.HRAPL_ResumeBuffer(1);` 恢复挂起的 1 号，越过当前断点一次。 |
| `void HRAPL_StopBuffer(BufferId id);` | `controller.HRAPL_StopBuffer(1);` 结束 1 号的当前执行，取消等待，保留编译结果和变量。 |
| `void HRAPL_StartProject(const BufferIds& ids = {});` | `controller.HRAPL_StartProject({1, 3});` 启动或继续 1、3 号。运行中的保持位置。 |
| `void HRAPL_DebugProject(const BufferIds& ids = {});` | `controller.HRAPL_DebugProject({1, 3});` 按启动规则执行，并启用各自的断点。 |
| `void HRAPL_StepProject(const BufferIds& ids = {});` | `controller.HRAPL_StepProject({1, 3});` 对 1、3 号分别申请单步。目标须已停止或挂起，只要其中一个正在运行，就拒绝整组请求并抛出 `std::logic_error`。 |
| `void HRAPL_PauseProject(const BufferIds& ids = {});` | `controller.HRAPL_PauseProject({1, 3});` 挂起选中的运行项，保留断点和等待位置。 |
| `void HRAPL_ResumeProject(const BufferIds& ids = {});` | `controller.HRAPL_ResumeProject({1, 3});` 仅恢复选中且挂起的项。不会启动已停止的主程序。 |
| `void HRAPL_StopProject(const BufferIds& ids = {});` | `controller.HRAPL_StopProject({1, 3});` 停止选中项，取消等待，保留编译结果、变量和调试设置。 |
| `void HRAPL_SetBreakpoint(BufferId id, std::size_t source_line);` | `controller.HRAPL_SetBreakpoint(id, 4);` 在源码第 4 行设断点。行号从 1 开始，必须位于原始源码范围内。执行到有效单元首行、且已启用断点时才会命中。`BLOCK` 断点设在其首行。 |
| `void HRAPL_ClearBreakpoint(BufferId id, std::size_t source_line);` | `controller.HRAPL_ClearBreakpoint(id, 4);` 移除对应断点。已挂起的 Buffer 仍由宿主显式恢复。 |
| `std::vector<std::size_t> HRAPL_GetBreakpoints(BufferId id) const;` | `const auto lines = controller.HRAPL_GetBreakpoints(id);` 返回指定 Buffer 已设置的全部断点行号，升序且不重复。无断点时返回空列表。编号未注册时抛出 `std::out_of_range`。 |
| `std::optional<std::size_t> HRAPL_GetBreakpointPosition(BufferId id) const;` | `if (const auto line = controller.HRAPL_GetBreakpointPosition(id)) { /* 显示 *line */ }` 仅在命中断点造成的挂起期间有值。普通暂停、等待或单步后可用 `HRAPL_GetSourceLine(id)` 查询最近执行行。 |

**按需编译**　启动、调试和单步先统一编译所选范围内尚未编译的程序，失败时不启动任何新程序，其他项的执行位置和变量保持不变。已编译项继续使用上次成功的版本。显式编译后务必先检查所有所选编号的 `HRAPL_GetFault(id)`，有错误就不要启动。单项启动、调试或单步遇到正在运行的目标会抛出 `std::logic_error`。批量启动和调试不会重启正在运行的程序。

**查询一个 Buffer 的全部断点**　注册后即可调用 `HRAPL_GetBreakpoints(id)`，无需启动调试。返回的是查询时的副本。添加或清除断点后，重新查询即可刷新列表。

```cpp
// 假设 0 号已注册，源码至少有 8 行，初始没有断点。
controller.HRAPL_SetBreakpoint(0, 8);
controller.HRAPL_SetBreakpoint(0, 4);
controller.HRAPL_SetBreakpoint(0, 8);
const auto lines = controller.HRAPL_GetBreakpoints(0);  // {4, 8}

controller.HRAPL_ClearBreakpoint(0, 4);
const auto remaining = controller.HRAPL_GetBreakpoints(0);  // {8}
```

**断点和单步**　首次普通启动忽略断点，调试启动后断点持续启用。命中时只挂起对应 Buffer。例如 0 号命中断点后，调用 `controller.HRAPL_StepBuffer(0);` 申请单步。下一次正常的 `RT()` 会处理该请求，其他运行中的 Buffer 照常执行。单步按钮无需额外调用 `RT()`。

### 系统周期

| 接口签名 | 用法与条件 |
|---|---|
| `const ProjectTick& RT();` | `const auto& statuses = controller.RT();` 每周期调用一次，按编号升序检查全部普通 Buffer，只返回各项在本轮结束时的 `Status`。所有程序都已停止或挂起时也照常调用。 |

从同一张状态表按编号读取状态。假设 0 号和 3 号都已注册，周期回调可这样写。

```cpp
const auto& statuses = controller.RT();
const ACSPL::Status status0 = statuses.at(0);
const bool running3 = statuses.at(3) == ACSPL::Status::running;
```

`ACSPL::ProjectTick` 是 `std::map<BufferId, Status>`。每个已注册的普通 Buffer 都有一个状态值，编号可不连续。空工程返回空表。编号可能未注册时，用 `statuses.find(id) != statuses.end()` 判断是否存在。控制器在注册时为状态表分配存储，每次 `RT()` 复用。用 `const auto&` 读取可避免复制整张表。需要跨周期保留状态时，像上面的 `status0` 一样按值复制。

### 周期状态、故障和变量

| `ACSPL::Status` | PST 基本值 | 调用 `RT()` 时的含义 |
|---|---|---|
| `not_compiled` | `0x00` | 已注册但未编译，脚本不执行。未注册的编号不在状态表中。 |
| `compiled` | `0x01` | 已编译且主程序未执行。编译后即可扫描已启用的 `ON`，包括尚未启动或已停止的主程序。需要阻止后续触发时，可在脚本中用 `DISABLEON` 关闭对应编号的自动例程。 |
| `running` | `0x03` | 正常执行、执行自动例程或处于 `TILL`、`WAIT`。 |
| `suspended` | `0x07` | 暂停、命中断点或单步后再次挂起。保持挂起期间保留执行位置，后续周期不推进该脚本。 |

每个 Buffer 在本周期最多执行一个普通源码行或一个 `BLOCK`，分号组合共享执行单元。等待和块内循环可跨周期。所有 Buffer 共用本轮的单调时钟采样。先执行的脚本对共享变量的修改在本轮对后执行的脚本可见。状态表反映整轮结束时的状态。例如 0 号执行一行后仍在运行，接着 3 号执行 `PAUSE 0`，本轮的 `statuses.at(0)` 就是 `ACSPL::Status::suspended`。

轴控指令执行时直接调用宿主桥接函数，例如 `PTP` 调用 `HRAPL_AxisPTP`。`RT()` 的状态表不包含运动参数或 `INTERRUPT` 计数。独立生成的 C 接口可从上下文中读取这些数据。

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
| `void HRAPL_ResetBuffer(BufferId id);` | `controller.HRAPL_ResetBuffer(id);` 对应 `#SR`。停止、清除该 Buffer 的诊断、丢弃编译结果及局部变量，保留已载入的源码快照和原有断点。下一次启动可以按需编译。 |

Debug 和 Release 采用相同的故障契约。`HRAPL_CompileProject` 的返回类型为 `void`，编译失败记录诊断后返回。在 `HRAPL_GetFault(id)` 中可看到例如 `Buffer 0 (host-demo.pro): line 2: unknown variable: SS`。若带有旧编译结果，失败后 `HRAPL_GetStatus(id)` 仍可能是 `compiled`。成功编译、启动已有程序或重置 Buffer 会清除该 Buffer 的编译诊断。运行故障经 `RT()` 停止出错的 Buffer，其他 Buffer 继续调度。通过 `HRAPL_GetFault(id)` 读取，例如 `line 2: division by zero`。对多数需要已注册编号的宿主操作，错误编号仍会抛出 `std::out_of_range`。文件加载、非法参数和某些调度顺序错误同样可能抛出异常。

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
        controller.HRAPL_StartProject();

        for (unsigned cycle = 0; cycle < 8; ++cycle) {
            if (cycle == 2) controller.HRAPL_SetVariableValue(id, "ready", 1);
            const auto& statuses = controller.RT();
            if (const auto fault = controller.HRAPL_GetFault(id); !fault.empty()) {
                std::cerr << fault << '\n';
                return 1;
            }
            if (statuses.at(id) == ACSPL::Status::compiled) {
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

前两个周期保留在 `TILL`，第 3 个周期由宿主写入 `ready = 1` 后继续，第 5 个周期执行 `STOP` 并输出 `100`。该循环是有界示例。实际总线每次进入周期回调时执行一次 `RT()`。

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

`budget_ns` 是单次原生 `ACSPL_RT` 执行预算，单位为纳秒。有效时钟配合零预算可记录 `last_ns`、`peak_ns` 而不检查超时。超出非零预算后在当前执行单元返回时锁存 `ACSPL_OVERRUN`，提前发生的数值故障优先记录。`ACSPL_NUMERIC` 包括除零、非有限值和整数越界，`ACSPL_CALL_STACK` 表示子程序栈错误，`1117` 表示正常执行流直接到达 `ON`，`1208`、`1209` 分别表示函数路径缺少 `RET` 和直接进入 FASTCALL 定义，`3114` 表示执行到末尾仍未执行 `STOP`。计时预算覆盖被调度的脚本执行工作，实际总线周期还要计入通信、采样和主机应用的开销。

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

四种模式均可附加 `--dbuffer 文件路径`。保存下一节的公共声明和写入方脚本后，可运行 `HRAPL_Test compile producer.pro build/generated --dbuffer shared.dbuf`，生成结果只含当前脚本及其公共声明。

`--max-line-tokens` 默认 `128`，参数必须为正整数。`--max-ticks` 默认 `10000`，适用于 `run` 和调试器每次 `continue`。`--set NAME=VALUE` 可重复给出，运行和调试入口在脚本开始前依次写入数值变量。遇到分号组合长行或较长的 BLOCK 时，可显式加 `--max-line-tokens 640`。

## 公共声明和跨周期调用

### 共享数据的生命周期

D-Buffer 先于普通脚本解析，可定义轴别名、全局变量、结构体及函数。结构体类型可供各 Buffer 使用，实例的可见范围由 `GLOBAL` 决定。文件末尾可单独写一行 `STOP`，详见[作用域示例](#syntax-20)。HRAPL 不预置 X、Y 等轴名，实际项目可在 D-Buffer 声明，随后直接使用。修改文件后须重新加载源码快照。

| 数据 | 作用范围 | 保留到何时 |
|---|---|---|
| 普通局部变量 | 本 Buffer | STOP 后保留。重新编译时按初值创建，ClearBufferVariables 直接清零。 |
| D-Buffer 中不带 `GLOBAL` 的结构体实例 | 仅 D-Buffer 内的代码可按名称引用 | HRAPL 为每个普通 Buffer 的 D-Buffer 函数保留独立存储。重新编译该 Buffer 时恢复初值。 |
| GLOBAL | 同一个 ACSPL 对象中链接的 Buffer | 局部重编译沿用未选项持有的同名共享值。全部持有者一起重编译时按初值建立。 |
| GLOBAL STATIC | D-Buffer 声明，同一对象共享 | 取消编译、重编译和再次启动后保留。重新初始化、销毁对象或退出进程后丢失。 |
| HRAPL_DeclareGlobal | 宿主登记，后续编译导入 | 和 STATIC 一样保存在内存里。未连接控制器终端，未实现 #VGV 和闪存。 |
| 形参和函数局部变量 | 当前函数调用 | 标量按值传入，局部声明执行时初始化。REF 和结构体直接访问调用者的存储。 |

如需验证双 Buffer 数据共享，在宿主程序的工作目录中自行创建以下三个 UTF-8 文件。三个代码块分别保存，再运行下方的 C++ 示例。

**公共文件** `shared.dbuf`

```acspl
! D-Buffer 不参与主程序调度。
AXISDEF FeedAxis = 0
GLOBAL INT count
GLOBAL STATIC INT starts = 10
GLOBAL STRING message(16)
GLOBAL REAL samples(2)
STRUCT Reading {
    REAL value
    VOID increase(REAL stepSize) {
        value = value + stepSize
        RET
    }
}
GLOBAL Reading current
INT nextCount(INT stepSize) {
    WAIT 1
    count = count + stepSize
    RET count
}
STOP
```

**Buffer 0** 的 `producer.pro` 写入共享数据，并调用一次包含 WAIT 的公共函数。

```acspl
INT seq
starts = starts + 1
message = "ok"
current.increase(2.5)
samples(FeedAxis) = current.value
seq = nextCount(3)
STOP
```

**Buffer 1** 的 `consumer.pro` 读取另一个 Buffer 的状态。前三行查询发生在不同周期，每一行得到当时的状态。

```acspl
INT running, compiled, suspended
REAL received
running = PST(0).#RUN
compiled = PST(0).#COMPILED
suspended = PST(0).#SUSPEND
TILL count >= 3
IF message = "ok"
    received = samples(FeedAxis) + current.value
END
STOP
```

### C++ 双 Buffer 运行示例

宿主每周期只调用一次 `RT()`，先推进 0 号写入方，再推进 1 号读取方。这里用仿真时钟，每轮增加 1 ms，便于重复验证 WAIT。换成实际总线时可传入自己的单调纳秒时钟。示例用 GetFault 检查编译和运行失败，另用异常处理文件与参数错误。

```cpp
#include "ACSPL.hpp"
#include <iostream>
#include <stdexcept>

static std::uint64_t nowNs = 0;
static std::uint64_t HRAPL_ExampleClock() { return nowNs; }

int main() try {
    ACSPL controller;
    controller.HRAPL_Initialize(128, HRAPL_ExampleClock);
    controller.HRAPL_AddDBuffer("shared.dbuf");
    controller.HRAPL_DeclareGlobal("GLOBAL INT serialNumber = 6");
    controller.HRAPL_AddBuffer(0, "producer.pro");
    controller.HRAPL_AddBuffer(1, "consumer.pro");
    const ACSPL::BufferIds selected{0, 1};
    controller.HRAPL_CompileProject(selected);
    auto check = [&](unsigned id) {
        const auto error = controller.HRAPL_GetFault(id);
        if (!error.empty()) throw std::runtime_error(error);
    };
    check(0);
    check(1);
    controller.HRAPL_StartProject(selected);
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
        nowNs += 1000000;
        const auto& statuses = controller.RT();
        check(0);
        check(1);
        if (statuses.at(0) == ACSPL::Status::compiled && statuses.at(1) == ACSPL::Status::compiled) {
            const double received = controller.HRAPL_GetVariableValue(1, "received");
            std::cout << received << std::endl;
            return received == 5 ? 0 : 1;
        }
    }
    return 2;
} catch (const std::exception& error) {
    std::cerr << error.what() << std::endl;
    return 1;
}
```

### 方法、引用和普通函数

普通函数可先写签名，在主程序 STOP 后补定义。左花括号跟在签名后，右花括号独占一行。方法可以在 STRUCT 内直接定义，也可以先声明，随后用 `类型名::方法名` 实现。请将所有字段放在方法之前。

```acspl
! 成员方法、整结构引用、标量引用、跨周期嵌套返回。
STRUCT Counter {
    INT value
    REAL samples(2)
    VOID addValue(INT delta) {
        value = value + delta
        RET
    }
    REAL total()
}
REAL Counter::total() {
    RET value + samples(1)
}
VOID collect(Counter target, INT REF n)
REAL compute(Counter item)
Counter meter
INT count
REAL result
meter.addValue(2)
collect(meter, count)
result = compute(meter) + meter.total()
DISP "result=%g count=%d", result, count
STOP
VOID collect(Counter target, INT REF n) {
    LOOP 2
        n = n + 1
        target.addValue(n)
        WAIT 1
    END
    target.samples(1) = 0.5
    RET
}
REAL compute(Counter item) {
    REAL factor = 2
    TILL item.value >= 5
    RET item.total() * factor
}
```

`meter.addValue(2)` 先写入 2。`collect` 通过引用依次加 1 和 2，最终 `meter.value=5`、`count=2`。数组元素 `samples(1)` 为 0.5，`total()` 得到 5.5。`compute` 返回 11，最后的和为 16.5。

| 选择 | 调用方法 | 执行与限制 |
|---|---|---|
| 普通函数 | `result = twice(3)` | 调用时保存返回位置，之后各行按 RT 周期推进，RET 后回到调用点继续。允许在函数体使用循环、WAIT、TILL 和嵌套调用。 |
| FASTCALL | `result = Twice(3)` | 当前周期内执行完。函数体不能调用其他脚本函数，禁止等待、循环、DISP 和整结构形参。 |
| 标签子程序 | `CALL CollectData` | 通过 RET 恢复调用点。通过 Buffer 变量交换数据，无签名和返回表达式。 |

普通函数和 CALL 共用 32 层返回栈。普通函数按函数分配参数与局部槽位，递归和同一函数重入会报错。自动例程执行时也应避开尚未返回的同一函数。普通函数内的局部声明限 INT 和 REAL 标量，不能用 GOTO 或 CALL 跳到外部标签。普通函数不能直接放在 TILL 或 ON 的条件中。需要打印返回值时，先保存到变量再交给 DISP。

同一表达式中的跨周期调用会先执行并暂存返回值，再计算余下表达式。涉及自增或引用修改时，建议拆成多行，明确每一步的取值时刻。

## 脚本语法

各示例独立使用。标有文件名的代码分别保存。跨 Buffer 示例需要 C++ 宿主调度，通信终端缺项见末尾的迁移差异。

**源码书写**　[程序行与分号](#syntax-7)、[行尾注释与空行](#syntax-8)、[标识符与保留字](#syntax-9)、[关键字与名称大小写](#syntax-10)、[源码编码与词法预算](#syntax-11)、[轴号与轴组参数](#syntax-12)、[AXISDEF 轴名别名](#syntax-13)

**数据类型与作用域**　[INT 与 REAL 声明](#syntax-14)、[REAL 到 INT 赋值](#syntax-15)、[编译期初值](#syntax-16)、[数值 CONST](#syntax-17)、[LOCAL 与默认 Buffer 作用域](#syntax-18)、[GLOBAL 数值和字符串](#syntax-19)、[D-Buffer 公共声明区](#syntax-20)、[终端持久全局变量](#syntax-21)、[STATIC 持久存储](#syntax-22)、[普通变量赋值](#syntax-23)

**数组、矩阵、结构体与字符串**　[一维、二维数组声明和下标](#syntax-24)、[数组维度 DIM1 与 DIM2](#syntax-25)、[系统数组后缀索引](#syntax-26)、[STRUCT 类型和字段](#syntax-27)、[STRUCT 实例与点号访问](#syntax-28)、[STRUCT 数组与嵌套数组](#syntax-29)、[STRUCT 成员函数与整结构传递](#syntax-30)、[STRING 与 STRING 数组](#syntax-31)、[STRING 拼接与比较](#syntax-32)、[MATRIX 二维数据](#syntax-34)、[MATRIX 运算符与执行粒度](#syntax-35)

**数值与位表达式**　[十进制、十六进制与二进制常量](#syntax-36)、[ASCII 字符常量](#syntax-37)、[算术和优先级](#syntax-38)、[比较与条件组合](#syntax-39)、[按位与、或、异或及移位](#syntax-40)、[一元负号、位取反、逻辑非](#syntax-41)、[INT 后置自增](#syntax-42)、[用户整数选位和位赋值](#syntax-43)、[系统状态命名位与系统 I/O](#syntax-44)

**流程控制与同步**　[IF、ELSEIF、ELSE、END](#syntax-45)、[行内 IF](#syntax-46)、[WHILE 与 END](#syntax-47)、[LOOP 与 END](#syntax-48)、[SWITCH、CASE、DEFAULT](#syntax-49)、[BLOCK 与 END](#syntax-50)、[标签与 GOTO](#syntax-51)、[CALL 与子程序 RET](#syntax-52)、[WAIT 延时](#syntax-53)、[TILL 条件等待及超时](#syntax-54)、[TIME 时基](#syntax-55)、[ON 与自动例程 RET](#syntax-56)、[STOP 本 Buffer](#syntax-57)、[DISP 标量与格式化](#syntax-58)、[INTERRUPT 宿主事件](#syntax-59)

**程序与 Buffer**　[START 指定入口](#syntax-60)、[START/s 模拟开关](#syntax-61)、[STOP 带 Buffer 编号与 STOPALL](#syntax-62)、[PAUSE 与 RESUME](#syntax-63)、[ENABLEON 与 DISABLEON](#syntax-64)、[公共 Buffer 状态与 PST](#syntax-65)

**自定义函数**　[普通跨周期脚本函数](#syntax-66)、[FASTCALL 声明、定义与调用](#syntax-67)、[INT、REAL、VOID 返回和 RET](#syntax-68)、[REF 引用参数](#syntax-69)、[数组与复合形参](#syntax-70)、[函数可见性与 D-Buffer 全局函数](#syntax-71)

**终端、调试与生成代码**　[本地 CLI 单步与断点](#syntax-76)、[CLI 检查、解释执行与原生代码](#syntax-77)、[跨 Buffer 源码与原生上下文边界](#syntax-78)、[宿主编译错误查询](#syntax-79)

### 源码书写

<a id="syntax-7"></a>

#### 程序行与分号

执行单元内按顺序执行。等待或循环可跨周期，声明须独占一行。

```acspl
INT a, b
a = 1; b = a + 2
STOP
```

a 为 1，b 为 3。

<a id="syntax-8"></a>

#### 行尾注释与空行

引号外的 ! 开始注释。空行和注释没有执行周期，字符串中的 ! 原样保留。

```acspl
INT count
count = 2 ! 初始计数
DISP "Ready!"
STOP
```

打印 Ready!，count 为 2。

<a id="syntax-9"></a>

#### 标识符与保留字

变量名以字母或下划线开头，后面可以使用字母、数字和下划线。HRAPL 检查关键字和已登记的系统变量，未覆盖全部原厂保留字。

```acspl
INT counter1, _local
counter1 = 5
_local = counter1
STOP
```

_local 是用户起的变量名，值为 5。

<a id="syntax-10"></a>

#### 关键字与名称大小写

**支持**　关键字不区分大小写，字符串和字符常量保留原大小写。

**不支持**　用大小写区分变量或标签。Count 和 count 会被识别为同一名称。

```acspl
int Counter
counter = 2
COUNTER = Counter + 1
stop
```

Counter 和 counter 指向同一变量，最终为 3。

<a id="syntax-11"></a>

#### 源码编码与词法预算

源码读取兼容 UTF-8 BOM 与 CRLF，CLI 和无参 HRAPL_Initialize() 默认限制普通行或整个 BLOCK 为 128 个词法单元。仅构造对象时上限为 512。

```text
HRAPL_Test check program.pro --max-line-tokens 256
```

超过给定预算时，编译诊断包含行号。

<a id="syntax-12"></a>

#### 轴号与轴组参数

**支持**　用整型变量、AXISDEF、括号轴组或适用的 INT 向量指定轴号。

**不支持**　轴号超出 0～63。仅 ENABLE、DISABLE、HALT、KILL、FCLEAR、SPLIT 和 GO 接受 ALL。

```acspl
INT X = 0, Y = 1
ENABLE (X,Y)
STOP
```

默认打印目标轴 [0,1]。X、Y 是 INT，可在运行中重新赋值。

<a id="syntax-13"></a>

#### AXISDEF 轴名别名

**支持**　在 D-Buffer 统一定义 0～63 的轴别名，也能在各 Buffer 中定义本地别名。

**不支持**　运行时修改别名，或在普通 Buffer 中重复声明已导入的同名别名。

```acspl
AXISDEF X = 0, Y = 1
INT axis_number
axis_number = Y
STOP
```

axis_number 为 1。给 Y 重新赋值会编译失败。

### 数据类型与作用域

<a id="syntax-14"></a>

#### INT 与 REAL 声明

同一声明可列出多个同类型变量。INT 保存有符号 int32 范围内的值，REAL 保存有限 binary64。

```acspl
INT count, mode
REAL position
position = 1.25
STOP
```

position 为 1.25，两个 INT 变量初值都是 0。

<a id="syntax-15"></a>

#### REAL 到 INT 赋值

脚本普通赋值及数值初值使用最近整数，正负的半整数向远离零的方向取整，越界或非有限值报错。数值宿主写接口仍截去小数部分。

```acspl
INT positive, negative
positive = 2.6
negative = -2.5
STOP
```

positive 为 3，negative 为 -3。

<a id="syntax-16"></a>

#### 编译期初值

标量可使用单个数值或已声明常量。数组使用嵌套括号并检查元素数，字符串初值使用双引号。未指定值从零或空字符串开始。

```acspl
INT mode = 2
REAL values(2)(2) = ((1,2),(3,4))
STRING title(8) = "Ready"
STOP
```

mode 为 2，values(1)(0) 为 3，title 为 Ready。

<a id="syntax-17"></a>

#### 数值 CONST

支持 INT CONST、REAL CONST 与 GLOBAL 常量。声明值可由常量表达式计算。常量不能作为赋值目标。

```acspl
INT CONST N = 2 + 3
REAL CONST Scale = 0.5
REAL samples(N)
samples(0) = Scale
STOP
```

数组有 5 个元素，首项为 0.5。

<a id="syntax-18"></a>

#### LOCAL 与默认 Buffer 作用域

支持 LOCAL REAL 与 REAL LOCAL、默认局部以及省略类型的 LOCAL INT 默认写法。编译时建立 Buffer 私有存储。

```acspl
LOCAL REAL offset
INT LOCAL count
REAL gain
count = 2
STOP
```

count 为 2，仅本 Buffer 可见。

<a id="syntax-19"></a>

#### GLOBAL 数值和字符串

**支持**　从 D-Buffer 导入 GLOBAL，或按同名、同类型和同尺寸链接多个 Buffer。可共享数值、数组、矩阵、字符串及公共结构体字段。

**不支持**　独立生成的原生上下文自动共享变量。

```acspl
! Buffer 0 和 Buffer 1 均声明
GLOBAL INT sharedCounter
GLOBAL STRING state(16)
sharedCounter = sharedCounter + 1
STOP
```

两个 Buffer 从初值 0 依次运行一次后，共享计数为 2。

<a id="syntax-20"></a>

#### D-Buffer 公共声明区

用 `HRAPL_AddDBuffer(path)` 加载一次声明文件。普通 Buffer 可以直接使用其中的结构体类型、全局实例、轴别名、普通函数和 FASTCALL。

| 在 D-Buffer 中的写法 | 普通 Buffer 能做什么 |
|---|---|
| `STRUCT Counter { ... }` | 使用 `Counter` 声明自己的局部实例。 |
| `GLOBAL Counter sharedCounter` | 直接读写 `sharedCounter.value`，所有已链接的 Buffer 共享该字段。 |
| `Counter scratch` | 无法直接读写该实例。普通 Buffer 可另行声明同名实例，两者独立。 |
| 文件末尾的 `STOP` | 可省略。它只标记 D-Buffer 文件结束，不占用 RT 周期，也不会停止普通 Buffer。 |

**D-Buffer 文件** `shared.dbuf`

```acspl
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
```

**Buffer 0** 首次运行时，局部实例的值为 7，`nextValue()` 使用 D-Buffer 内的实例，返回 1。

```acspl
Counter scratch
scratch.value = 7
sharedCounter.value = scratch.value + nextValue()
STOP
```

**Buffer 1** 在同一工程中等 0 号运行结束后再启动，`result` 为 8。

```acspl
INT result
result = sharedCounter.value
STOP
```

若把 1 号的第 2 行改成 `result = scratch.value`，编译会在该行报错。1 号没有自己的 `scratch`，也不能直接访问 D-Buffer 或 0 号的局部实例。宿主按编号查询变量时遵循同样的可见范围。

**语法限制**　末尾的 `STOP` 可带分号或行尾注释，后面只允许空行和注释。D-Buffer 顶层仍禁止赋值、运动指令和 `ON`。普通数值、字符串和矩阵变量仍须声明为 `GLOBAL`。

<a id="syntax-21"></a>

#### 终端持久全局变量

**支持**　宿主调用 HRAPL_DeclareGlobal 注册一行 GLOBAL 声明。后续编译可见，值保留到重新初始化或销毁对象。

**不支持**　原厂在线通信终端、#VGV 和进程退出后的保存。

```cpp
controller.HRAPL_DeclareGlobal(
    "GLOBAL INT serialNumber = 6");
```

下次编译可读取 serialNumber，初值为 6。

<a id="syntax-22"></a>

#### STATIC 持久存储

**支持**　D-Buffer 的 GLOBAL STATIC 在同一控制器对象中跨停止、取消编译和重新编译保留。

**不支持**　在普通 Buffer 中声明 STATIC，也无法在重新初始化或断电后恢复旧值。

```acspl
! shared.dbuf
GLOBAL STATIC INT starts = 10
```

```acspl
! producer.pro
starts = starts + 1
STOP
```

首次运行后为 11，同一对象重编译再运行后为 12。

<a id="syntax-23"></a>

#### 普通变量赋值

支持向可写用户标量、数组元素、字段和字符串赋值。系统变量的能力另外按各自条目列出。

```acspl
INT x
x = 4 + 2
STOP
```

x 为 6。

### 数组、矩阵、结构体与字符串

<a id="syntax-24"></a>

#### 一维、二维数组声明和下标

尺寸须为正整数常量表达式。访问时检查每个下标是否为整数且在范围内。编译存储上限为每 Buffer 1048576 槽。

```acspl
REAL sample(10), data(2)(3)
data(1)(2) = 5
sample(0) = data(1)(2)
STOP
```

sample(0) 为 5。

<a id="syntax-25"></a>

#### 数组维度 DIM1 与 DIM2

通过 .DIM1 和 .DIM2 获取编译期长度。一维向量的 DIM2 为 0，标量的 DIM1 为 1、DIM2 为 0。

```acspl
REAL data(2)(3)
INT rows, columns
rows = data.DIM1
columns = data.DIM2
STOP
```

rows 为 2，columns 为 3。

<a id="syntax-26"></a>

#### 系统数组后缀索引

**支持**　已注册轴变量可用括号或数字后缀读取，如 FPOS(0) 和 FPOS0。

**不支持**　读取真实反馈。查询只打印参数并返回 0。

```acspl
REAL pos
pos = FPOS0
pos = FPOS(0)
STOP
```

两种写法都读取 0 号轴，默认值为 0。

<a id="syntax-27"></a>

#### STRUCT 类型和字段

**支持**　在 D-Buffer 或本地定义数值、数组、STRING 和嵌套结构体字段。D-Buffer 可以声明私有实例和 `GLOBAL` 共享实例，见[作用域示例](#syntax-20)。

**不支持**　递归类型、MATRIX 字段。字段必须先于方法声明。

```acspl
STRUCT Sample {
    INT count
    REAL trace(2)
}
Sample meas
STOP
```

meas 包含一个整数和两个实数。

<a id="syntax-28"></a>

#### STRUCT 实例与点号访问

按字段和下标读写，字段数据在声明时建立。标量、数组及一些常量初值可在类型定义时设置。

```acspl
STRUCT Sample {
    REAL trace(2)
}
Sample meas
meas.trace(1) = 7
STOP
```

meas.trace(1) 为 7。

<a id="syntax-29"></a>

#### STRUCT 数组与嵌套数组

支持结构体实例的一维数组以及嵌套实例各自的下标。每个实例保有独立字段存储。

```acspl
STRUCT Cell {
    INT value
}
STRUCT Row {
    Cell part(2)
}
Row items(2)
items(1).part(0).value = 5
STOP
```

第二个 Row 中第一个 Cell 的 value 为 5。

<a id="syntax-30"></a>

#### STRUCT 成员函数与整结构传递

**支持**　在类型内定义方法，或声明后用类型名::方法名实现。整体参数按引用传递，成员改动写回实例。

**不支持**　自定义构造函数、以结构体数组元素调用方法或传递整个数组。

```acspl
STRUCT Box {
    INT value
    VOID bump() {
        value = value + 1
        RET
    }
}
Box b
b.bump()
STOP
```

b.value 从 0 变成 1。

<a id="syntax-31"></a>

#### STRING 与 STRING 数组

每个字符串容量为 1～254 字节。超出容量的初始化或写入报错。公开数值变量接口不读写字符串，脚本可通过 DISP 输出。

```acspl
STRING message(16), titles(8)(2) = ("Hi","Bye")
message = titles(0)
STOP
```

message 为 Hi。

<a id="syntax-32"></a>

#### STRING 拼接与比较

**支持**　用 + 拼接，按字节区分大小写，用 = 或 <> 比较。可给整个比较加括号。

**不支持**　只给比较左侧的拼接式加括号，如 (a+b)=c。可改写成 (a+b=c)。

```acspl
STRING text(16), head(8) = "Re", tail(8) = "ady"
INT ready
text = head + tail
ready = (text = "Ready")
STOP
```

text 为 Ready，ready 为 1。

<a id="syntax-34"></a>

#### MATRIX 二维数据

验证二维尺寸及初始化形状。矩阵可使用普通二维下标访问，按行连续存储。

```acspl
MATRIX m(2)(2) = ((1,2),(3,4))
m(1)(0) = 10
STOP
```

第二行第一列改为 10。

<a id="syntax-35"></a>

#### MATRIX 运算符与执行粒度

**支持**　单次矩阵运算可用 `+`、`-`、`*`、`.*`、`/`。编译检查尺寸，一次 RT 内完成并写回。

**不支持**　通过 SETCONF(325,0,值) 设置阈值，将大矩阵运算分到多个周期。

```acspl
MATRIX A(2)(2) = ((1,2),(3,4)), B(2)(2)
B = A .* A
B = B * (1 + 1)
STOP
```

B 的两行分别为 (2,8) 和 (18,32)。

### 数值与位表达式

<a id="syntax-36"></a>

#### 十进制、十六进制与二进制常量

接受 E 指数、0X/0B 前缀。非十进制整数按 32 位字解析并解释符号位。

```acspl
INT mask
REAL level
mask = 0x10 | 0b0011
level = 2.5E-2
STOP
```

mask 为 19，level 为 0.025。

<a id="syntax-37"></a>

#### ASCII 字符常量

保留大小写和引号内的 !。一个字符对应 0～127 的 ASCII 值。

```acspl
INT code
code = 'A'
STOP
```

code 为 65。

<a id="syntax-38"></a>

#### 算术和优先级

**支持**　按优先级计算 +、-、*、/、%。使用双精度，赋给 INT 时再转换。除零报错。

**不支持**　根据两个 INT 操作数自动切换为整数除法。在 HRAPL 中 5/2 得 2.5。

```acspl
REAL x, r
x = (1 + 2) * 2 / 3
r = 5.5 % 2
STOP
```

x 为 2，r 为 1.5。

<a id="syntax-39"></a>

#### 比较与条件组合

赋值和表达式中的等号由上下文区分。比较结果可用于算术、按位运算和分支。

```acspl
INT result
result = (2 <= 3) & (4 <> 5)
STOP
```

两个比较都成立，result 为 1。

<a id="syntax-40"></a>

#### 按位与、或、异或及移位

二元 ~ 为异或。使用有符号 32 位字表示结果，右移做符号扩展，移位量须为 0～31 的整数。

```acspl
INT mask
mask = ((0x10 | 0b11) ~ 1) << 1
STOP
```

mask 为 36。二元 ~ 表示按位异或。

<a id="syntax-41"></a>

#### 一元负号、位取反、逻辑非

按原厂优先级先处理括号和选位，再处理一元运算。也接受一元正号。

```acspl
INT mask, flag
mask = ~0x10
flag = ^0
STOP
```

mask 为 -17，flag 为 1。

<a id="syntax-42"></a>

#### INT 后置自增

可单独执行或嵌入表达式。表达式使用自增前的值，目标支持 INT 标量、数组元素和字段。越界报错。

```acspl
INT counter = 2, before
before = counter++
counter++
STOP
```

before 为 2，counter 最终为 4。

<a id="syntax-43"></a>

#### 用户整数选位和位赋值

支持数字、命名常量及括号内的整数选位表达式。写位目标必须为 INT，其他位保持原值。

```acspl
INT word, selected
word.(2 + 1) = 4
selected = word.3
STOP
```

word 为 8，selected 为 1。普通 INT 位写入将非零值视作 1。

<a id="syntax-44"></a>

#### 系统状态命名位与系统 I/O

**支持**　按名读取轴状态位和 MFLAGS，按数字或表达式读取 IN 和 OUT，写 OUT 或 MFLAGS 的整字或单个位。

**不支持**　写入 IN。默认读数为 0，写入只打印，不驱动设备。

```acspl
INT inputBit
inputBit = IN(0).3
OUT(0).2 = inputBit
STOP
```

默认读到 0，随后打印 OUT(0).2 = 0。

### 流程控制与同步

<a id="syntax-45"></a>

#### IF、ELSEIF、ELSE、END

支持多行、嵌套以及行内分支。条件为非零时成立。

```acspl
INT mode = 1, result
IF mode = 0
    result = 2
ELSEIF mode = 1
    result = 5
ELSE
    result = 9
END
STOP
```

执行 ELSEIF 分支，result 为 5。

<a id="syntax-46"></a>

#### 行内 IF

可插入以分号分隔的语句，同一行内用 END 收尾。条件或语句含易歧义括号时可改为多行写法。

```acspl
INT n = 1
IF n = 1 n = 3; END
STOP
```

n 为 3。

<a id="syntax-47"></a>

#### WHILE 与 END

每轮重新求值。普通执行和 BLOCK 内的循环回跳均会保留位置供下一周期继续。

```acspl
INT n
WHILE n < 3
    n++
END
STOP
```

n 达到 3 时退出。

<a id="syntax-48"></a>

#### LOOP 与 END

入口计算次数，按最近整数转换。运行时按调用层保存循环状态。

```acspl
INT n
LOOP 3
    n++
END
STOP
```

执行三次自增，n 为 3。

<a id="syntax-49"></a>

#### SWITCH、CASE、DEFAULT

要求 INT 选择表达式和互不重复的 INT 常量分支。DEFAULT 可省略。分支 END 与 SWITCH 的 END 各自收尾。

```acspl
INT mode = 1, result
SWITCH mode
CASE 1:
    result = 5
END
DEFAULT:
    result = 9
END
END
STOP
```

进入 CASE 1，result 为 5。

<a id="syntax-50"></a>

#### BLOCK 与 END

**支持**　块内可用 IF、WHILE、LOOP、SWITCH 和普通命令。等待或回跳时保留执行位置。

**不支持**　嵌套 BLOCK，或在块内定义标签、声明变量。

```acspl
INT n
BLOCK
    n = 2
    n = n + 3
END
STOP
```

两次赋值在一个执行单元内完成，n 为 5。

<a id="syntax-51"></a>

#### 标签与 GOTO

标签在 Buffer 层级可前向引用。可把标签和命令写在同一行。编译时检查标签是否存在。

```acspl
INT n
GOTO Report
n = 99
Report: n = 7
STOP
```

跳过 99，n 为 7。

<a id="syntax-52"></a>

#### CALL 与子程序 RET

只在同一 Buffer 调用，支持嵌套及回到同一行的下一条命令。调用层上限 32。

```acspl
INT n
CALL AddOne; n = n + 2
STOP
AddOne:
n++
RET
```

子程序先加 1，返回同一行后再加 2，n 为 3。

<a id="syntax-53"></a>

#### WAIT 延时

首次求值并记录截止条件，后续 RT 轮询，不阻塞等待。负时长触发错误。

```acspl
WAIT 20
STOP
```

从首次执行 WAIT 起计时，满 20 ms 后继续。

<a id="syntax-54"></a>

#### TILL 条件等待及超时

条件未成立时保留当前命令，带超时的等待到期后继续。公开 Buffer 状态保持 running，可另查询等待标志。

```acspl
INT ready
TILL ready = 1, 20
STOP
```

ready 为 1 或等待达到 20 ms 时继续。

<a id="syntax-55"></a>

#### TIME 时基

使用宿主单调时钟，同一个周期内的 TIME 读取一致。C++ 类从创建或初始化起计，生成 C 从 ACSPL_Init 起计。

```acspl
REAL elapsed
elapsed = TIME
STOP
```

elapsed 为宿主时钟相对初始化时刻的毫秒数。

<a id="syntax-56"></a>

#### ON 与自动例程 RET

**支持**　顶层 ON 在条件由假变真时触发，按源码顺序选择，RET 返回。已编译的空闲 Buffer 也能响应。

**不支持**　在控制块内声明 ON，或在自动例程执行期间嵌套触发另一例程。

```acspl
INT ready, count
STOP
ON ready = 1
    count++
RET
```

在 C++ 宿主中启动工程并持续调用 `RT()`。将 ready 由 0 改为 1，count 增加 1，保持高电平不会反复触发。

<a id="syntax-57"></a>

#### STOP 本 Buffer

无参数 STOP 完成当前 Buffer 的脚本，保留已编译代码、变量和调试设置。未执行 STOP 直接走到程序末尾触发 3114。

```acspl
INT n
n = 1
STOP
```

STOP 后仍能读取 n，值为 1。

<a id="syntax-58"></a>

#### DISP 标量与格式化

**支持**　向宿主标准输出打印数值和 STRING，支持转义，宽度和精度上限均为 1024。

**不支持**　用 DISPCH 选择通信通道，或将脚本自定义函数直接用作 DISP 参数。

```acspl
STRING title(8) = "Ready"
DISP "value=%.2f, state=%s", 1.25, title
STOP
```

打印 value=1.25, state=Ready。

<a id="syntax-59"></a>

#### INTERRUPT 宿主事件

**支持**　解释器按周期统计 `INTERRUPT` 的执行次数，同一周期的多条指令累加。命令行 `run` 显示非零计数。独立生成的 C 接口可读取 `ctx.interrupt_count`。

**不支持**　通过 C++ 的 `controller.RT()` 读取中断次数、配置 ACS 通信中断或通过控制器通信通道发送中断事件。

```acspl
INTERRUPT; INTERRUPT
STOP
```

首个周期的命令行输出包含 `INTERRUPT count=2`，下个周期重新计数。

### 程序与 Buffer

<a id="syntax-60"></a>

#### START 指定入口

**支持**　C++ 工程可从指定行或标签启动已编译且停止的 Buffer。宿主每周期继续调用一次工程 `RT()`。

**不支持**　独立生成的单脚本启动其他 Buffer，或对已运行的目标重复发出 START。

```acspl
! Buffer 0 先让 Buffer 1 执行起始的 STOP
WAIT 0
START 1, Entry
STOP
```

```acspl
! Buffer 1
STOP
Entry: STOP
```

本例用 `HRAPL_StartProject({0, 1})` 同时启动两者。也可只启动 0 号，并预先编译 1 号。第一周期 Buffer 0 执行 `WAIT 0`，Buffer 1 执行 `STOP`。第二周期 Buffer 0 发出 `START 1, Entry`，此时目标已编译且停止。Buffer 1 在本轮从 Entry 执行。如果目标编号更小，已轮到过它，就等下一轮才执行。

<a id="syntax-61"></a>

#### START/s 模拟开关

**支持**　识别 START/s 并从目标脚本起点执行 ACSPL 语句。

**不支持**　解释或模拟 G-Code。/s 不产生设备仿真效果。

```acspl
START/s 1
STOP
```

目标须已编译且停止。该指令从 Buffer 1 起点执行脚本。

<a id="syntax-62"></a>

#### STOP 带 Buffer 编号与 STOPALL

**支持**　C++ 工程可停止指定或全部已登记的 Buffer，保留编译结果。

**不支持**　独立生成的单脚本停止其他 Buffer。此时 STOPALL 只影响自身。

```acspl
STOP 1
STOPALL
```

先停止 1 号 Buffer，随后停止全部 Buffer。

<a id="syntax-63"></a>

#### PAUSE 与 RESUME

**支持**　工程内的脚本可按编号挂起和恢复 Buffer。宿主用 `HRAPL_PauseProject()` 和 `HRAPL_ResumeProject()` 控制整个工程，持续调用 `RT()`。

**不支持**　独立生成的单脚本跨 Buffer 暂停或恢复其他程序。

```acspl
PAUSE 1
RESUME 1
STOP
```

目标须已运行，恢复后从挂起位置继续。

<a id="syntax-64"></a>

#### ENABLEON 与 DISABLEON

**支持**　C++ 工程可按编号切换自动例程，无参时对全部已登记的 Buffer 生效。

**不支持**　独立生成的单脚本切换其他 Buffer 的自动例程。

```acspl
DISABLEON (1)
ENABLEON (1)
STOP
```

先关后开 1 号 Buffer 的自动例程。这两个命令只控制 `ON` 的触发，不影响主程序的启动、暂停或恢复。

<a id="syntax-65"></a>

#### 公共 Buffer 状态与 PST

C++ 工程中脚本 PST(id) 与 HRAPL_GetProgramState(id) 读取同一状态。断点挂起时 #RUN 和 #SUSPEND 同时置位。

```acspl
INT paused
paused = PST(0).#SUSPEND
STOP
```

查询被挂起的 0 号 Buffer 时返回 1。独立 CLI 默认读 0。

### 自定义函数

<a id="syntax-66"></a>

#### 普通跨周期脚本函数

**支持**　普通 INT、REAL、VOID 函数按周期执行，支持前置声明、局部数值标量、嵌套调用、循环、WAIT、TILL 和 RET。

**不支持**　递归或同一函数重入、局部数组、在 ON 或 TILL 条件中调用跨周期函数。

```acspl
INT twice(INT n)
INT result
result = twice(3)
STOP
INT twice(INT n) {
    WAIT 1
    RET n * 2
}
```

等待完成后 result 为 6。

<a id="syntax-67"></a>

#### FASTCALL 声明、定义与调用

**支持**　单周期执行，支持数值标量、同型标量 REF、局部标量、赋值、IF、内置或桥接数值函数和 RET。

**不支持**　循环、WAIT、TILL、嵌套调用用户函数和结构体成员方法。

```acspl
INT result
INT FASTCALL Twice(INT x);
result = Twice(3)
STOP
INT FASTCALL Twice(INT x) {
    RET x * 2
}
```

当前执行单元内 result 为 6。

<a id="syntax-68"></a>

#### INT、REAL、VOID 返回和 RET

普通函数和 FASTCALL 都支持 INT、REAL、VOID。INT 结果四舍五入，VOID 使用空 RET。漏执行 RET 会触发故障。

```acspl
REAL result
REAL FASTCALL Average(REAL a, REAL b);
result = Average(1,3)
STOP
REAL FASTCALL Average(REAL a, REAL b) {
    RET (a + b) / 2
}
```

result 为 2。

<a id="syntax-69"></a>

#### REF 引用参数

**支持**　普通函数和 FASTCALL 可用同类型标量 REF 修改调用者变量。普通函数还可按引用接收结构体。

**不支持**　把字面量、不同类型或数组元素传给标量 REF。

```acspl
VOID bump(INT REF n)
INT x = 1
bump(x)
STOP
VOID bump(INT REF n) {
    n = n + 1
    RET
}
```

x 被引用修改为 2。

<a id="syntax-70"></a>

#### 数组与复合形参

**支持**　普通函数接收同类型结构体实例，直接读写其中的标量、固定长度数组和嵌套字段。

**不支持**　单独的变长数组形参、结构体数组形参或 FASTCALL 的复合形参。

```acspl
STRUCT Box {
    INT value
}
VOID setBox(Box obj)
Box b
setBox(b)
STOP
VOID setBox(Box obj) {
    obj.value = 5
    RET
}
```

b.value 改为 5。

<a id="syntax-71"></a>

#### 函数可见性与 D-Buffer 全局函数

**支持**　D-Buffer 定义普通函数或 FASTCALL，项目中的各 Buffer 可直接调用。普通 Buffer 的函数仅在本地可见。

**不支持**　从原厂通信终端直接调用公共函数。

```acspl
! shared.dbuf
INT twice(INT n) {
    RET n * 2
}
```

```acspl
! producer.pro
INT result
result = twice(3)
STOP
```

普通 Buffer 直接调用公共函数，result 为 6。

### 终端、调试与生成代码

<a id="syntax-76"></a>

#### 本地 CLI 单步与断点

CLI debug 支持 break、delete、continue、step、where、print 等动作。C++ 接口在首次单步时定位首行，后续暂停状态下的单步请求由下一次 RT 推进一个单元。

```text
HRAPL_Test debug program.pro
break 3
continue
where
step
```

第 3 行需为可执行行。命中后用 step 执行一个周期。

<a id="syntax-77"></a>

#### CLI 检查、解释执行与原生代码

HRAPL_Test check 检查语法。run 解释执行。compile 生成 acspl.cpp / acspl.h 供 C++17 构建。生成上下文各自独立，大部分本地语言行为与解释器一致。

```text
HRAPL_Test check program.pro
HRAPL_Test run producer.pro --dbuffer shared.dbuf
HRAPL_Test compile program.pro build/generated
```

check 仅检查，run 解释执行，compile 输出 C++ 源文件和头文件。

<a id="syntax-78"></a>

#### 跨 Buffer 源码与原生上下文边界

**支持**　C++ 宿主每周期调用一次 `RT()`，统一调度所有已注册的普通 Buffer，并共享匹配的 GLOBAL 数据。

**不支持**　独立生成的单脚本跨 Buffer 调度。同一脚本的多个上下文也不会自动共享变量。

```cpp
controller.HRAPL_AddBuffer(0, "first.pro");
controller.HRAPL_AddBuffer(1, "second.pro");
controller.HRAPL_CompileProject();
```

两个文件的匹配 GLOBAL 声明链接到同一存储。

<a id="syntax-79"></a>

#### 宿主编译错误查询

编译失败后用 HRAPL_GetFault 读取 Buffer、路径、源码行和原因。批量编译在所有编译与链接成功后统一替换旧结果。

```cpp
controller.HRAPL_CompileProject();
auto fault = controller.HRAPL_GetFault(0);
```

无故障时返回空字符串。显式传入非空列表时逐个检查所选编号，省略参数或列表为空时逐个检查全部已登记编号。

## 数值、数组与矩阵函数

表格里的函数示例是可组合的代码片段。独立运行时在末尾补上 `STOP`。三角函数的角度以弧度计，反三角函数接受的是比值。例如 60° 的正弦为 `SIN(60 * 3.141592653589793 / 180)`，而 `ASIN(0.5)` 返回约 0.523599 弧度。`ASIN(60)` 超出输入范围 [-1,1]，触发运行故障。

语法列中的方括号表示可选参数。示例片段可放入 Buffer 中，以 `STOP` 结束。三角函数以弧度为单位。矩阵的输入、输出尺寸在编译时核对，奇异矩阵或非有限结果会触发运行故障。

### 数值函数

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>ABS(x)</code> | 计算绝对值。 | <code>DISP ABS(-5)</code> | 输出 5。 | src/functions.cpp:34，src/runtime.cpp:257 |
| <code>ACOS(x)</code> | 返回 [0, π] 弧度。输入超出 [-1, 1] 时报运行故障。 | <code>DISP ACOS(0)</code> | 输出 约 1.5708。 | src/functions.cpp:35，src/runtime.cpp:257 |
| <code>ASIN(x)</code> | 返回 [−π/2, π/2] 弧度。输入超出 [-1, 1] 时报运行故障。 | <code>DISP ASIN(1)</code> | 输出 约 1.5708。 | src/functions.cpp:36，src/runtime.cpp:257 |
| <code>ATAN(x)</code> | 返回弧度。 | <code>DISP ATAN(1)</code> | 输出 约 0.785398。 | src/functions.cpp:37，src/runtime.cpp:257 |
| <code>ATAN2(y,x)</code> | 按参数符号确定象限，执行 std::atan2(y,x)，返回弧度。 | <code>DISP ATAN2(1,-1)</code> | 输出 约 2.35619。 | src/functions.cpp:38，src/runtime.cpp:257 |
| <code>CEIL(x)</code> | 向正无穷取整。结果类型为 REAL。用于 SWITCH 时请先赋给 INT 变量。 | <code>DISP CEIL(-1.2)</code> | 输出 -1。 | src/functions.cpp:39，src/runtime.cpp:257 |
| <code>COS(x)</code> | 返回余弦，角度参数为弧度。 | <code>DISP COS(0)</code> | 输出 1。 | src/functions.cpp:40，src/runtime.cpp:257 |
| <code>EXP(x)</code> | 计算 e 的 x 次幂。EXP(1000) 会报非有限值故障，原版会返回最大实数。 | <code>DISP EXP(0)</code> | 输出 1。 | src/functions.cpp:41，src/runtime.cpp:257 |
| <code>FLOOR(x)</code> | 向负无穷取整。结果类型为 REAL。用于 SWITCH 时请先赋给 INT 变量。 | <code>DISP FLOOR(-1.2)</code> | 输出 -2。 | src/functions.cpp:42，src/runtime.cpp:257 |
| <code>HYPOT(x,y)</code> | 计算两条直角边对应的斜边长度。 | <code>DISP HYPOT(3,4)</code> | 输出 5。 | src/functions.cpp:43，src/runtime.cpp:257 |
| <code>LDEXP(x,n)</code> | 计算 x × 2^n。n 须在 C++ int 范围内，小数截向零。非有限结果触发故障。 | <code>DISP LDEXP(1.5,3)</code> | 输出 12。 | src/functions.cpp:44，src/runtime.cpp:257 |
| <code>LOG(x)</code> | 计算自然对数。x≤0 时触发运行故障。 | <code>DISP LOG(1)</code> | 输出 0。 | src/functions.cpp:48，src/runtime.cpp:257 |
| <code>LOG10(x)</code> | 计算常用对数。x≤0 时触发运行故障。 | <code>DISP LOG10(1000)</code> | 输出 3。 | src/functions.cpp:49，src/runtime.cpp:257 |
| <code>POW(x,y)</code> | 计算 x 的 y 次幂。结果非有限时触发运行故障。 | <code>DISP POW(2,5)</code> | 输出 32。 | src/functions.cpp:50，src/runtime.cpp:257 |
| <code>ROUND(x)</code> | 舍入至最近整数，恰为半值时远离零。表达式按整数类型处理。 | <code>DISP ROUND(-2.5)</code> | 输出 -3。 | src/functions.cpp:51，src/runtime.cpp:257 |
| <code>SIGN(x)</code> | 按输入为负、零、正返回 −1、0、1。 | <code>DISP SIGN(-9)</code> | 输出 -1。 | src/functions.cpp:53，src/runtime.cpp:257 |
| <code>SIN(x)</code> | 返回正弦，角度参数为弧度。 | <code>DISP SIN(0)</code> | 输出 0。 | src/functions.cpp:54，src/runtime.cpp:257 |
| <code>SQRT(x)</code> | 计算平方根，x<0 时触发运行故障。 | <code>DISP SQRT(81)</code> | 输出 9。 | src/functions.cpp:55，src/runtime.cpp:257 |
| <code>TAN(x)</code> | 返回正切，角度参数为弧度。 | <code>DISP TAN(0.7853981633974483)</code> | 输出 约 1。 | src/functions.cpp:56，src/runtime.cpp:257 |
| <code>SQUARE(x)</code> | 返回 x × x。结果非有限时触发运行故障。 | <code>DISP SQUARE(-4)</code> | 输出 16。 | src/functions.cpp:57 |
| <code>MAX2(a,b)</code> | 返回两个标量中较大的值。 | <code>DISP MAX2(7,3)</code> | 输出 7。 | src/functions.cpp:58 |

### 自有函数示例

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>FUNdemo1()</code> | 返回 10，验证零参数宿主调用。 | <code>DISP FUNdemo1()</code> | 输出 10。 | functions/functions.def:2，functions/host_functions.cpp:10 |
| <code>FUNdemo2(x)</code> | 返回 x × 2，验证单参数宿主调用。 | <code>DISP FUNdemo2(7)</code> | 输出 14。 | functions/functions.def:2，functions/host_functions.cpp:15 |
| <code>FUNdemo3(x,y)</code> | 返回 x − y，验证双参数和嵌套调用。 | <code>DISP FUNdemo3(FUNdemo2(9),FUNdemo1())</code> | 输出 8。 | functions/functions.def:2，functions/host_functions.cpp:20 |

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
| <code>MATRIXADD(A,B,C) 或 C = A + B</code> | 矩阵逐元素相加，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXADD(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 6,8,10,12。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXSUB(A,B,C) 或 C = A - B</code> | 矩阵逐元素相减，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXSUB(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 -4,-4,-4,-4。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXMUL(A,B,C) 或 C = A * B</code> | 矩阵乘积。A 的列数等于 B 的行数，C 形状为 A 行数 × B 列数。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMUL(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 19,22,43,50。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXMULSC(A,k,C) 或 C = A * k</code> | 按标量 k 缩放 A，C 与 A 同尺寸。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMULSC(A,3,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 3,6,9,12。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXMULEW(A,B,C) 或 C = A .* B</code> | 对应元素相乘，A、B、C 尺寸相同。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((5,6),(7,8))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXMULEW(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 5,12,21,32。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXDIV(A,B,C) 或 C = A / B</code> | 右除，即 A × inv(B)。B 须为匹配的可逆方阵，C 与 A 同尺寸。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX B(2)(2)=((1,0),(0,2))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXDIV(A,B,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,1,3,2。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXIDENT(C)</code> | 将方阵 C 就地改写为单位矩阵。 在同一执行单元内完成。 | <code>MATRIX C(2)(2)</code><br><code>MATRIXIDENT(C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,0,0,1。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXTRANS(A,C)</code> | 交换行列，C 形状为 A 列数 × A 行数。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXTRANS(A,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,3,2,4。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>MATRIXINV(A,C)</code> | 计算方阵 A 的逆，C 与 A 同尺寸。奇异矩阵触发运行故障。 在同一执行单元内完成。 | <code>MATRIX A(2)(2)=((2,0),(0,4))</code><br><code>MATRIX C(2)(2)</code><br><code>MATRIXINV(A,C)</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 0.5,0,0,0.25。 | src/compiler.cpp:1324，src/matrix_kernel.inc:80 |
| <code>C = A</code> | 复制同尺寸矩阵。也可用 A + B、A - B、A * B、A * k、A .* B、A / B 的单运算赋值写法。 | <code>MATRIX A(2)(2)=((1,2),(3,4))</code><br><code>MATRIX C(2)(2)</code><br><code>C = A</code><br><code>DISP C(0)(0),&quot;,&quot;,C(0)(1),&quot;,&quot;,C(1)(0),&quot;,&quot;,C(1)(1)</code> | 按行输出 1,2,3,4。 | src/compiler.cpp:1367，src/matrix_kernel.inc:80 |

### 文本输出

| 名称与调用 | 用法与限制 | 示例 | 预期 | 源码 |
| --- | --- | --- | --- | --- |
| <code>DISP 项[,项…] 或 DISP &quot;格式模板&quot;, 值[,值…]</code> | 向宿主标准输出写入并刷新。支持 %d/%i/%u/%x/%X/%e/%E/%f/%g/%G/%c/%s、%%、宽度和精度（不超过 1024），以及常用转义。变量字符串中的百分号原样输出。 | <code>DISP &quot;位置 %.2f，状态 %s&quot;, 12.5, &quot;OK&quot;</code> | 输出 位置 12.50，状态 OK，随后换行。 | src/compiler.cpp:1159，src/runtime.cpp:397，src/display_kernel.inc:107 |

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
| <code>PTP</code> | <code>HRAPL_AxisPTP</code> | <code>PTP[/e/f/m/q/r/v/w/z] axes, target₁[, target₂ …][, speed][, end_speed][, delay]</code> | 每轴一个目标。/r 表示相对位移，目标后按 /v、/f、/q 顺序附加参数。执行时将参数交给宿主桥接函数。同一执行单元最多一条 PTP。 | <code>PTP/r/v 2, 7, 20</code> | 2 号轴，相对位移 7，指定速度 20 |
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
| <code>TIME</code> |  | 用宿主单调时钟提供经过的毫秒数。工程内各 Buffer 在同一 RT 周期共享一次采样。 | <code>REAL now_ms</code><br><code>now_ms = TIME</code> |

## 系统变量读写

### Buffer 状态字

C++ 工程中，`PST(id)` 与 `HRAPL_GetProgramState(id)` 共用状态机。未注册或未编译时为 0，已编译但停止时为 1，运行时为 3，挂起时为 7。WAIT 和 TILL 期间保持运行位。自动例程执行期间额外置位 0x80。

| 位 | 掩码 | 脚本示例 | 用途 |
|---|---|---|---|
| #COMPILED | 0x01 | `ready = PST(1).#COMPILED` | 判断是否有可执行程序 |
| #RUN | 0x02 | `active = PST(1).#RUN` | 运行或挂起时为 1 |
| #SUSPEND | 0x04 | `paused = PST(1).#SUSPEND` | 暂停、断点和单步挂起 |
| #DEBUG | 0x20 | `legacy = PST(1).#DEBUG` | 原厂废弃位，HRAPL 保持 0 |
| #AUTO | 0x80 | `busy = PST(1).#AUTO` | 自动例程活动时为 1 |

### 桥接函数和参数

[接口声明](../functions/ACSPLHostFunctions.hpp) 与 [默认实现](../functions/system_variables.cpp) 采用 `extern "C" double HRAPL_…(const double* args) noexcept`。每个读入口接收一个索引，CTIME 读入口接收空指针。写入口的三个参数依次为索引、位号和值。CTIME 使用索引 0，整字和实数写入的位号为 -1。`HRAPL_CheckSystemBit` 校验单个位号，合法时原样返回。写入成功返回 0，非法索引或参数返回 NaN 并触发脚本故障。

轴号范围为 0～63。IN 和 OUT 端口用非负整数，实际端口数量由设备桥接限制。数字后缀写法限 0～63，较大的端口号使用括号。位号为 0～31，可写为 `.3`、`.(bitIndex)` 或已登记的位名。系统位写入值限 0 或 1。默认读操作不会回显上一次写入。

#### PST

各 Buffer 执行状态位。常用 #COMPILED、#RUN、#SUSPEND，#AUTO 表示自动例程活动。

**支持**　只读 C++ 工程状态字和命名位。未知编号读 0，挂起状态字为 7。

**不支持**　脚本写 PST、查询 D-Buffer。独立 CLI 和生成代码默认返回 0。

```acspl
INT active, mask
mask = PST(0)
active = PST(0).#RUN
STOP
```

入口为 `HRAPL_GetProgramState`、`HRAPL_ReadPST`。

#### MFLAGS

电机配置位掩码，包含默认连接等设置。

**支持**　按整字、位号或命名位读写。轴 0～63，位 0～31，位值 0 或 1。

**不支持**　改变电机配置。写入只打印，读值始终为 0。

```acspl
INT flag
MFLAGS(0).#DEFCON = 1
flag = MFLAGS0.#DEFCON
STOP
```

入口为 `HRAPL_ReadMFLAGS`、`HRAPL_WriteMFLAGS`。

#### VEL

规划速度默认值，由运动命令的显式速度覆盖。

**支持**　按轴号 0～63 读写 REAL 速度。写入打印轴号和参数，默认读 0。

**不支持**　保存设定值或改变实际运动的速度。

```acspl
REAL v
VEL(0) = 20
v = VEL(0)
STOP
```

入口为 `HRAPL_ReadVEL`、`HRAPL_WriteVEL`。

#### ACC

运动规划的加速度参数，轴组通常取领轴设置。

**支持**　按轴号 0～63 读写 REAL 加速度。写入打印轴号和参数，默认读 0。

**不支持**　保存设定值或改变实际运动的加速度。

```acspl
REAL v
ACC(0) = 100
v = ACC(0)
STOP
```

入口为 `HRAPL_ReadACC`、`HRAPL_WriteACC`。

#### DEC

运动规划的减速度参数。

**支持**　按轴号 0～63 读写 REAL 减速度。写入打印轴号和参数，默认读 0。

**不支持**　保存设定值或改变实际运动的减速度。

```acspl
REAL v
DEC(0) = 90
v = DEC(0)
STOP
```

入口为 `HRAPL_ReadDEC`、`HRAPL_WriteDEC`。

#### JERK

运动规划的加加速度参数。

**支持**　按轴号 0～63 读写 REAL 加加速度。写入打印轴号和参数，默认读 0。

**不支持**　保存设定值或改变实际运动的加加速度。

```acspl
REAL v
JERK(0) = 500
v = JERK(0)
STOP
```

入口为 `HRAPL_ReadJERK`、`HRAPL_WriteJERK`。

#### KDEC

KILL 或故障停止时的减速度参数。

**支持**　按轴号 0～63 读写 REAL 快速减速度。写入打印轴号和参数，默认读 0。

**不支持**　保存设定值或改变实际运动的快速减速度。

```acspl
REAL v
KDEC(0) = 300
v = KDEC(0)
STOP
```

入口为 `HRAPL_ReadKDEC`、`HRAPL_WriteKDEC`。

#### IN

通用数字输入的当前状态。

**支持**　只读输入字和 0～31 位，默认返回 0。

**不支持**　写入 IN 或采集实际输入信号。

```acspl
INT level
level = IN(0).3
STOP
```

入口为 `HRAPL_ReadIN`。

#### OUT

通用数字输出的当前状态，可读写。

**支持**　整字、单个位读写，位号为 0～31。

**不支持**　驱动设备或回读写入值。写入仅打印，读值始终为 0。

```acspl
INT level
OUT(0).2 = 1
level = OUT0.2
STOP
```

入口为 `HRAPL_ReadOUT`、`HRAPL_WriteOUT`。

#### CTIME

控制器周期时间，单位 ms，可用值依控制器型号。

**支持**　读取默认值 1 ms。允许写入 0.2、0.25、0.5、1，打印周期请求。

**不支持**　改变 RT 调度频率或 WAIT 时基。写入后仍读 1 ms。

```acspl
REAL period
CTIME = 0.5
period = CTIME
STOP
```

入口为 `HRAPL_ReadCTIME`、`HRAPL_WriteCTIME`。

### MFLAGS 位名

下表按位号升序排列。位名可用于读和写，例如 `MFLAGS(0).#DEFCON = 1` 与 `MFLAGS(0).17 = 1` 调用同一写入口。

| 位号 | 对应位名 |
|---|---|
| 0～3 | `#DUMMY`、`#OPEN`、`#MICRO`、`#HOME` |
| 4～7 | `#STEPPER`、`#ENCLOOP`、`#STEPENC`、`#NANO` |
| 8～11 | `#BRUSHL`、`#BRUSHOK`、`#PHASE2`、`#DBRAKE` |
| 12～15 | `#INVENC`、`#INVDOUT`、`#NOTCH`、`#NOFILT` |
| 16～19 | `#BI_QUAD`、`#DEFCON`、`#FASTSC`、`#ENMOD` |
| 20～23 | `#DUALLOOP`、`#LINEAR`、`#ABSCOMM`、`#BRAKE` |
| 24～27 | `#HSSI`、`#GANTRY`、`#BI_QUAD1`、`#HALL` |
| 28～31 | `#INVHALL`、`#MODULO`、`#USER1`、`#USER2` |


### 常见故障排查

| 现象 | 诊断与处理 |
|---|---|
| `D-Buffer line N` | 检查公共文件第 N 行。顶层可写声明、函数定义及可选的末尾 `STOP`。普通 Buffer 从各自文件的第 1 行开始计数。 |
| `read-only system variable` | IN 和 PST 仅可读。需要写数字输出时用 OUT。 |
| `returned a non-finite value` | 检查函数输入范围、轴号、端口、位值或 CTIME 的允许值。 |
| `function ended without RET` | 给每条执行路径补 RET，VOID 函数也要显式返回。 |
| `recursive function call` | 检查直接或间接递归，确认自动例程未重入被中断的同一普通函数。 |
| `unknown variable` | 检查声明顺序、变量名及 D-Buffer 是否加载。 |
| TILL 一直等待 | 确认宿主每周期调用一次 `RT()`，对应 Buffer 正在运行且未挂起。默认 IN 一直返回 0，可用宿主写入的用户变量演示条件变化。 |

<a id="migration"></a>

## ACSPL+ 迁移差异

下表列出从原厂工程迁移时需单独核对的语法。逐项函数和轴指令状态见随附的对照工作簿。

| 原厂项目 | HRAPL 当前范围 | 原厂手册 |
| --- | --- | --- |
| D-Buffer 公共声明区 | 支持　GLOBAL、AXISDEF、STRUCT、普通函数、FASTCALL 和可选的末尾 STOP。普通 Buffer 可使用结构体类型和 GLOBAL 实例，不能直接访问私有实例。<br>不支持　顶层赋值、运动指令、ON、默认预置轴名和控制器闪存保存。 | 编程指南 §2.3.3，pp.37–38 |
| 终端持久全局变量 | 支持　宿主调用 HRAPL_DeclareGlobal 注册一行 GLOBAL 声明。后续编译可见，值保留到重新初始化或销毁对象。<br>不支持　原厂在线通信终端、#VGV 和进程退出后的保存。 | ACSPL+ Programmer’s Guide v3.14 §3.3.2，p.56 |
| STATIC 持久存储 | 支持　D-Buffer 的 GLOBAL STATIC 在同一控制器对象中跨停止、取消编译和重新编译保留。<br>不支持　普通 Buffer 声明 STATIC、重新初始化或断电后恢复。 | ACSPL+ Commands & Variables Reference Guide v3.14 §3.19.7，p.573 |
| STRUCT 成员函数与整结构传递 | 支持　在类型内定义方法，或声明后用类型名::方法名实现。整体参数按引用传递，成员改动写回实例。<br>不支持　自定义构造函数、以结构体数组元素调用方法或传递整个数组。 | 编程指南 §3.5.4–3.5.5，pp.62–64 |
| 系统字符串 SN、PN、VR | 本工程实现用户 STRING 数据，未提供这三项控制器元数据。 | ACSPL+ Programmer’s Guide v3.14 §3.2.8.3，p.54 |
| 普通跨周期脚本函数 | 支持　普通 INT、REAL、VOID 函数按周期执行，支持前置声明、局部数值标量、嵌套调用、循环、WAIT、TILL 和 RET。<br>不支持　递归或同一函数重入、局部数组、在 ON 或 TILL 条件中调用跨周期函数。 | ACSPL+ Programmer’s Guide v3.14 §3.8.2，p.68 |
| 数组与复合形参 | 支持　普通函数接收同类型结构体实例，直接读写其中的标量、固定长度数组和嵌套字段。<br>不支持　单独的变长数组形参、结构体数组形参或 FASTCALL 的复合形参。 | ACSPL+ Programmer’s Guide v3.14 §3.8.3.3–3.8.3.4，p.71 |
| 原厂通信终端编译与执行 | 支持单个、勾选多个或全部编译和启动。脚本及 CLI 不解析 ACS 通信终端协议。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.6.1–6.3.6.2，p.924 |
| 原厂通信终端暂停、停止、取消编译 | 宿主支持单个、勾选多个或全部暂停、恢复和停止。按编号取消编译。没有 # 终端协议。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.6.3–6.3.6.4，p.925 |
| 原厂通信终端单步、调试与断点 | 支持单个和批量调试、单步，断点按编号及源码行设置。没有 # 终端协议。 | ACSPL+ Commands & Variables Reference Guide v3.14 §6.3.7，p.927 |
| 原厂终端变量查询 | 可以用 CLI debug 的 print 和 vars 或读取公开宿主变量与状态接口，没有 ? 查询协议。 | ACSPL+ Programmer’s Guide v3.14 §3.6.1，p.64 |

原厂运动选项中的段缓冲数组、LINE 与 ARC 的 `/o` 数组绑定，以及 `IMM`、`SAFETYCONF`、`ENCINIT`、`ENCREAD` 等入口当前未实现。应用采用 C++ 类接口时可用 `HRAPL_GetProgramState(id)` 查询 PST 位。脚本可读 `PST(id)`。独立运行的 CLI 和原生程序默认读 0。单脚本原生上下文中的 `GLOBAL` 存储与 C++ 项目内跨 Buffer 共享语义不同。

参考资料为《ACSPL+ Commands & Variables Reference Guide》v3.14 和《ACSPL+ Programmer’s Guide》v3.14。源码位置用于定位当前实现，章节和页码用于对照原厂行为。
