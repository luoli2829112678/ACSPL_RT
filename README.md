# ACSPL_RT

独立实现的 ACSPL+ 风格实时语言子集。编译器、模拟执行器、调试器和总线 Demo 均使用 C++17。主机工具把脚本编译为带源码行号的内部指令，供模拟和调试使用，也可以生成可交叉编译的 C++17 状态机。生成的头文件公开 C ABI。项目无需 Python、ACS SDK 或 STExecEngine。

[HRAPL 使用手册](docs/HRAPL使用手册.md)逐项列出宿主接口、脚本语法、函数和轴控桥接，并附调用示例。

## C++ 类接口

项目提供公开头文件 `include/ACSPL.hpp` 和 CMake 目标 `ACSPL::ACSPL`。应用添加本项目为子目录后，链接该目标并包含 `ACSPL.hpp`。

| 操作 | 接口 |
|---|---|
| 初始化并清空全部 Buffer | `HRAPL_Initialize(max_line_tokens = 128, clock = nullptr)` |
| 添加 Buffer 并读取文件 | `HRAPL_AddBuffer(id, path)`，路径为 UTF-8 编码的 `std::string` |
| 公共声明 | `HRAPL_AddDBuffer(path)` 在编译前载入一份声明文件，`HRAPL_DeclareGlobal("GLOBAL INT count")` 由宿主登记内存持久变量 |
| 编译 | `HRAPL_CompileBuffer(id)` 对应 `#C`，`HRAPL_CompileProject()` 批量编译 |
| 启动或恢复运行 | `HRAPL_StartBuffer(id)` 对应 `#X`，沿用 Buffer 的调试设置 |
| 启动或恢复调试运行 | `HRAPL_DebugBuffer(id)` 对应 `#XD`，命中断点时挂起 |
| 挂起或恢复当前执行 | `HRAPL_PauseBuffer(id)` 对应 `#P`，`HRAPL_ResumeBuffer(id)` 对应 `RESUME` |
| 执行一个周期 | `RT(id)`，返回状态、可选 PTP 请求和中断次数 |
| 单步 | `HRAPL_StepBuffer(id)` 对应 `#XS`。停止时定位首行，挂起时请求下一周期执行 |
| 设置和查询断点 | `HRAPL_SetBreakpoint(id, line)`、`HRAPL_ClearBreakpoint(id, line)`、`HRAPL_GetBreakpoints(id)`、`HRAPL_GetBreakpointPosition(id)` |
| 查询状态、PST 和最近执行行 | `HRAPL_GetStatus(id)`、`HRAPL_GetProgramState(id)`、`HRAPL_GetSourceLine(id)` |
| 查询等待和编译或运行故障 | `HRAPL_IsWaiting(id)`、`HRAPL_IsTimedWaiting(id)`、`HRAPL_GetFault(id)` |
| 读写变量 | `HRAPL_GetVariableValue(id, name)`、`HRAPL_SetVariableValue(id, name, value)` |
| 清零已停止的 Buffer 的局部变量 | `HRAPL_ClearBufferVariables(id)` |
| 停止或停止并取消编译 | `HRAPL_StopBuffer(id)` 对应 `#S`，`HRAPL_ResetBuffer(id)` 对应 `#SR` |

| Buffer 状态 | `HRAPL_GetStatus(id)` | PST 状态位 |
|---|---|---|
| 未编译 | `Status::not_compiled` | `0x00` |
| 已编译，未执行 | `Status::compiled` | `0x01` (`#COMPILED`) |
| 运行中 | `Status::running` | `0x03` (`#COMPILED`、`#RUN`) |
| 挂起 | `Status::suspended` | `0x07` (`#COMPILED`、`#RUN`、`#SUSPEND`) |

`HRAPL_GetProgramState(id)` 返回 PST 位掩码。挂起时 `#RUN` 和 `#SUSPEND` 同时置位，`RT` 以 `suspended` 为准停止推进。状态转换依据 ACSPL+ 参考手册的 PST 表和 Buffer 状态图，并用 SPiiPlus 3.14 模拟器验证。[ACSPL+ 命令与变量参考手册 v3.12，§3.10.9、§6.3.5–6](https://manuals.plus/m/01de08c4e50e4f7ca7a7ae0c4385271574e853f990d9c38abe1beffc28bcf73d)

宿主串行调用接口，每个周期都可调用 `RT(id)`。未注册的编号按未编译处理。未编译和挂起状态下，`RT` 保持执行位置，返回空运动请求和零次中断。已编译且空闲的 Buffer 可以触发已启用的 `ON` 自动例程。等待 `TILL` 或 `WAIT` 时 Buffer 保持 `running`，条件满足或计时到期时继续。未启动的 Buffer 第一次单步会按需编译、定位首行并挂起。之后每次单步执行一个周期，执行后再次挂起。如果当前行跨周期等待，可通过后续单步继续推进该行。

`STOP`、`HRAPL_StopBuffer` 和运行故障都使 Buffer 回到 `compiled`，并保留局部变量。运行错误通过 `HRAPL_GetFault(id)` 查询。再次启动已编译的 Buffer 会从首个执行单元开始。`HRAPL_ResetBuffer` 保留源码并释放编译结果及局部变量。`HRAPL_StartBuffer`、`HRAPL_DebugBuffer` 和 `HRAPL_StepBuffer` 可按需编译。

调用 `HRAPL_CompileBuffer` 或 `HRAPL_CompileProject` 后，使用 `HRAPL_GetFault(id)` 检查该 Buffer 的编译结果。编译失败时接口直接返回，故障消息包含 Buffer 编号、脚本路径、可用的源码行号和原因。批量编译在所有 Buffer 编译并链接成功后统一替换旧结果。按需编译失败时，Buffer 保持 `not_compiled`。

按 SPiiPlus 3.14 模拟器的行为，Buffer 首次通过 `#X` 运行时忽略已设置的断点。执行 `#XD` 后，该 Buffer 的断点保持启用，后续 `#X` 也会在断点处挂起。`#S` 和 `#SR` 保留此设置。

`HRAPL_EnableBuffer`、`HRAPL_DisableBuffer` 和 `HRAPL_IsBufferEnabled` 控制本项目的宿主执行许可。新增 Buffer 默认允许执行。关闭许可会挂起正在运行的 Buffer，重新允许后可显式恢复。

## 轴使能和运动示例

`examples/axis_motion.pro` 使能 0 号轴，再演示相对 PTP、默认速度 SPTP 和指定速度的多轴 SPTP。`examples/main.cpp` 演示如何加载脚本、编译工程、启动 Buffer 并按周期调用 `RT()`。默认轴控入口将请求参数打印到终端。项目构建一个 `HRAPL_Test` 可执行程序和 `HRAPL` 静态库。

## 快速开始

需要 CMake 3.20+ 和 C++17 编译器。在 PowerShell 中使用 Visual Studio 的 C++ 工具链：

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\HRAPL_Test.exe check examples/axis_motion.pro
.\build\Release\HRAPL_Test.exe compile examples/axis_motion.pro build/generated
.\build\Release\HRAPL_Test.exe run examples/axis_motion.pro
.\build\Release\HRAPL_Test.exe debug examples/axis_motion.pro
.\build\Release\HRAPL_Test.exe
```

如果使用 Ninja 等单配置生成器，可在配置时指定 `-DCMAKE_BUILD_TYPE=Release`，可执行文件在 `build/` 下。Linux 上也可以直接用 Make：

```sh
make demo
```

CLI 的 `check` 检查词法、语法、变量和控制块，错误带源码行号。它无法预知依赖运行时输入的除零或整数越界。`run` 打印每周期状态和最终变量，退出码 0 表示完成、1 表示错误、2 表示等待输入、3 表示达到周期上限。默认上限为 10000，可用 `--max-ticks N` 修改。

调试时可用 `break 3` 在 PTP 执行前设置断点，再用 `continue`、`where` 和 `step` 查看执行位置并单步运行。

交叉编译分两步。在开发机运行 `HRAPL_Test compile your.prg generated`，再用目标 C++17 工具链编译生成的 `acspl.cpp`，并把生成目录加入头文件路径。C 和 C++ 总线模块均可包含 `acspl.h`。为了与主机执行器保持一致，请保留 IEEE 浮点语义和逐步舍入，例如 GCC 或 Clang 使用 `-O2 -fno-fast-math -ffp-contract=off`。程序变更后重新生成、编译并链接。当前每个生成库包含一个静态程序，可为同一程序建立多个独立上下文。

## 在总线线程调用

```c
static ACSPL_Context ctx;
/* 初始化阶段 */
ACSPL_Init(&ctx, monotonic_clock_ns, script_budget_ns);
/* 每次总线回调，在输入采样之后执行 */
ACSPL_Status status = ACSPL_RT(&ctx);
/* status != ACSPL_FAULT 时，宿主读取本周期输出，按自身策略提交 */
```

变量名映射到生成头文件中的数字槽位。输入和输出的映射由宿主指定。每个上下文由一个线程独占，其他线程通过宿主的周期快照交换数据。ACSPL_Init 清零状态，并应用脚本中的变量初值。没有指定初值的变量从零开始。宿主写 INT 槽时应提供有符号 32 位范围内的整数。

调用一次最多推进一个执行单元，即一个普通源码行或一个 `BLOCK...END` 块。空行、注释、声明不占周期。TILL 条件为假时返回 `ACSPL_WAITING`，下次从该条件恢复。WAIT 对毫秒表达式求值一次，之后每次调用检查是否到期。宿主可传入单调纳秒时钟，默认使用系统单调时钟。生成接口的 `STOP` 返回 `ACSPL_DONE`，后续调用仍可检查已启用的 `ON` 条件。执行到末尾且未执行 `STOP` 返回 `ACSPL_FAULT` 并记录错误 3114。`source_line` 从 1 起算，发生故障时指向出错的命令。

所有轴控指令都在执行当周期调用 `functions/host_functions.cpp` 中对应的入口。单轴 PTP 还通过原有 `move_count` 和 `move` 字段提供该周期的运动参数。每个执行单元最多一个 PTP。编译生成的脚本如果使用轴控指令或自定义宿主函数，链接时加入 `functions/host_functions.cpp`。

## 4 kHz 调度和预算

250 µs 是整个总线回调的周期。script_budget_ns 应从整周期中扣除总线收发、轨迹、其他任务和余量后确定。编译器默认普通源码行或整个 BLOCK 上限 128 个词法单元，允许用 --max-line-tokens 修改。轴控打印和其他宿主回调均计入该行的执行耗时。打印可能阻塞，接入实时总线时应替换为目标平台的宿主实现。

clock_ns 应由宿主提供，使用实时线程可调用的单调纳秒时钟。传 NULL、0 可关闭测时。传有效时钟、0 可仅观察耗时。last_ns 和 peak_ns 覆盖该次 step 调用及计时边界附近的工作。超出指定预算会在该行返回后锁存 ACSPL_FAULT / ACSPL_OVERRUN，先前完成的赋值仍在上下文中。数值故障优先记录。宿主应在成功返回后发布输出，并定义故障时的输出策略。此监测无法中途抢占一行，也不涵盖其余总线回调。4 kHz 硬实时能力须在目标机和真实负载下验证。

## 语法范围

| 功能 | 写法 |
|---|---|
| 声明 | `INT`、`REAL`、`LOCAL`、`GLOBAL`、`INT CONST`、`REAL CONST`，支持编译期初值 |
| 数组、矩阵、结构体 | `REAL sample(2)(3)`、`sample(i)(j)`、`MATRIX m(2)(2)`、`STRUCT`、嵌套字段、`samples(i).value`、`sample.DIM1` 和 `sample.DIM2` |
| 字符串 | `STRING title(32)`、`STRING texts(32)(4)`、`+` 拼接、`=` 和 `<>` 比较 |
| 文本输出 | `DISP "位置 %.2f", position`、`DISP "状态 ", title`，支持常用数值格式、转义和多个输出项 |
| 矩阵运算 | `MATRIXADD`、`MATRIXSUB`、`MATRIXMUL`、`MATRIXMULSC`、`MATRIXMULEW`、`MATRIXDIV`、`MATRIXIDENT`、`MATRIXTRANS`、`MATRIXINV`，支持 `C = A + B` 等单个矩阵运算表达式 |
| 数组函数 | `AVG`、`COPY`、`DSHIFT`、`FILL`、`MAX`、`MAXI`、`MIN`、`MINI`、`SIZEOF` |
| 表达式 | 十进制、十六进制、二进制、ASCII 字符常量，算术、比较、位运算、位读写和整数后置自增 |
| 赋值 | x = expression，同一行以分号分隔，感叹号引出行尾注释 |
| 合并多行 | `BLOCK` 和对应的 `END` 各占一行，块内语句属于同一执行单元 |
| 控制流 | `IF / ELSEIF / ELSE / END`、行内 `IF 条件 指令; END`、`WHILE / END`、`LOOP / END`、`SWITCH / CASE / DEFAULT / END` |
| 子程序与跳转 | `label:`、`CALL label`、`RET`、`GOTO label`，目标限同一 Buffer |
| 脚本函数 | 普通 `INT/REAL/VOID` 函数可跨周期执行、等待、嵌套调用并传入结构体。支持成员方法、同类型标量 `REF` 和单周期 `FASTCALL` |
| 等待和停止 | `TILL 条件[, 超时毫秒]`、`WAIT 毫秒表达式`、`STOP` |
| 自动例程 | `ON 条件` 到 `RET`，条件从假变真时进入例程 |
| Buffer 调度 | C++ 项目脚本支持 `START`、`STOP`、`STOPALL`、`PAUSE`、`RESUME`、`ENABLEON`、`DISABLEON` |
| 数值函数 | `ABS`、`ACOS`、`ASIN`、`ATAN`、`ATAN2`、`CEIL`、`COS`、`EXP`、`FLOOR`、`HYPOT`、`LDEXP`、`LOG`、`LOG10`、`POW`、`ROUND`、`SIGN`、`SIN`、`SQRT`、`TAN` |
| 系统变量 | `TIME` 以毫秒为单位。轴状态和位置等读取示例为 `AST(0).#MOVE`、`MST(0).#ENABLED`、`FPOS0`，宿主占位返回 0 |
| Buffer 与设备变量 | C++ 工程中 `PST(id).#RUN` 读取真实程序状态。MFLAGS、VEL、ACC、DEC、JERK、KDEC、IN、OUT、CTIME 由 `functions/system_variables.cpp` 占位，写入只打印，读取默认 0，CTIME 默认 1 ms |
| 宿主事件 | `INTERRUPT`，通过本周期结果向宿主交付次数 |
| 轴指令 | `AXISDEF X = 0`、`ENABLE X`、`ENABLE (0,1)`、`FCLEAR ALL`、`HOME/e X, 34`、`PTP/r/v 2, 7, 20`、`JOG/v (0,1), 20, -+`，其余入口见 `functions/axis_commands.def` |

矩阵指令在编译时检查输入与输出尺寸。执行中可将输入矩阵用作目标，计算成功后才写回结果。奇异矩阵或非有限结果会触发运行故障。解释器与生成的 C++ 都在一个执行单元内完成计算，并在执行前分配临时空间。本项目未实现 ACSPL+ 控制器对大矩阵的跨周期调度，`MATRIXMUL`、`MATRIXINV` 和 `MATRIXDIV` 的耗时随矩阵规模增长，计入执行该行的周期预算。

`DISP` 写入宿主标准输出，输出耗时计入当前周期。格式宽度和精度上限为 1024。格式说明符只解析源码中的模板字面量，变量字符串中的百分号按原内容输出。

BLOCK 可包含普通指令、IF 分支、LOOP、WHILE 和 SWITCH。循环回跳、TILL 和 WAIT 可以跨周期，下一周期从保留的位置继续。断点设在 BLOCK 首行。下面的块在一个周期内依次完成两次赋值，结果为 14。

```text
REAL target
BLOCK
    target = 12
    target = target + 2
END
```

## 添加数值函数

`functions/` 集中存放添加自定义函数所需的三个文件：

| 文件 | 用途 |
|---|---|
| `ACSPLHostFunctions.hpp` | 声明桥接函数，签名为 `extern "C" double 符号名(const double* args) noexcept` |
| `host_functions.cpp` | 实现桥接，可以包含并调用应用其他 C++ 文件里的函数 |
| `functions.def` | 注册大写脚本名、参数个数和桥接函数，例如 `ACSPL_EXTERNAL_FUNCTION(FUNDEMO2, 1, HRAPL_FunDemo2)` |

重新构建后，脚本可调用 `FUNdemo1()`、`FUNdemo2(7)`、`FUNdemo3(9, 4)`，依次得到 10、14、5。零参数时 `args` 为 `nullptr`，其他调用按顺序从 `args[0]` 开始读取。编译器检查参数个数，运行时检查返回值是否有限。原生输出声明用到的桥接符号，交叉编译时将实现文件一并链接。

## 接入轴控

`functions/ACSPLHostFunctions.hpp` 为轴控入口注明用途和入参，`functions/axis_commands.def` 将脚本指令关联到入口。解释执行和生成的 C++ 共用这些入口，日志字段和值的说明使用中文，指令名和开关保留脚本中的写法。日志以 UTF-8 输出。 在 `functions/ACSPLHostFunctions.hpp` 中将 `DEBUG_API` 设为 `0` 并重新编译即可关闭这些回调日志，默认值为 `1`。

| 脚本 | 输出中的主要字段 |
| --- | --- |
| `SPTP 0, 100` | `目标轴=[0] 目标位置=[100] 指定速度=否` |
| `SPTP/v (0,1), 100, 200, 20` | `目标轴=[0,1] 目标位置=[100,200] 指定速度=是 速度=20` |
| `PTP/r/v 2, 7, 20` | `目标轴=[2]`、`目标位移=[7]`、`速度=20` |

位置和方向按轴列表的顺序显示。未指定速度时，日志显示 `指定速度=否`，速度由宿主的运动参数决定。POINT 的单个附加数值只有结合轨迹类型才能判断是速度还是时间间隔，回调将其记为 `速度或时间间隔`。运动等待和排队由接入的宿主实现处理。

可通过 `acspl::host::HRAPL_SetEnableHandler` 为单轴 `ENABLE` 绑定现有宿主回调。回调返回 0 表示成功，传入 `nullptr` 恢复默认打印。轴变量读取入口目前打印查询并返回 0。清除轴故障使用 `FCLEAR`，写位置参考见 `SET` 和 `TPOS(axis) = target`。`CONNECT` 与 `MASTER` 将目标轴和公式原文交给对应入口。`MPOINT` 与 `PROJECTION` 传入只读数组和尺寸，数组视图在回调期间有效。

## 兼容基线

项目以 ACSPL+ Programmer’s Guide 和 Commands & Variables Reference Guide v3.14 为对照。

- 数组下标从 0 开始，支持用表达式访问。越界或非整数下标触发运行故障。
- `CALL/RET` 支持同 Buffer 前向标签、嵌套调用及返回到同一行后续命令。调用深度最多 32。标签限 Buffer 层级。
- `TIME` 使用宿主单调时钟。类接口起点为控制器对象创建或 `HRAPL_Initialize`，生成的 C 接口起点为 `ACSPL_Init`。这是本地运行时的时钟起点。
- C++ 项目中的 `GLOBAL` 数值和字符串由声明一致的 Buffer 共享。`GLOBAL CONST` 的类型和值也会在 Buffer 之间核对。生成的单脚本 C++ 上下文各自保存变量，跨 Buffer 指令由 C++ 项目接口调度。

表达式按 binary64 运算，比较返回 0 或 1。脚本 INT 赋值取最近整数并检查 int32 范围。除零、非有限结果或整数越界会锁存数值故障，已执行的赋值保留。编译错误报告源码行号。

D-Buffer 的 `GLOBAL STATIC` 和宿主登记的全局变量在同一对象中跨重编译保留，重新初始化或进程结束后清除。暂未接入控制器闪存及终端协议。普通函数不支持递归、重入和独立数组形参，FASTCALL 函数体不支持循环。部分带段缓冲区的运动选项仍未实现。

## 文件

`src/` 包含编译器、主机运行时和 CLI。`templates/` 提供原生运行时骨架。参见[完整使用手册](docs/HRAPL使用手册.md)、[公共声明](examples/shared.dbuf)、[结构体与函数](examples/routines.pro)和[项目回归测试](tests/project.cpp)。

```sh
./build/HRAPL_Test run examples/producer.pro --dbuffer examples/shared.dbuf
./build/HRAPL_Test run examples/routines.pro
./build/HRAPL_Test run examples/system_variables.pro
ctest --test-dir build --output-on-failure
```
