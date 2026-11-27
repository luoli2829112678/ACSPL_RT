# ACSPL_RT

独立实现的 ACSPL+ 风格实时语言子集。编译器、模拟执行器、调试器和总线 Demo 均使用 C++17。主机工具把脚本编译为带源码行号的内部指令，供模拟和调试使用，也可以生成可交叉编译的 C++17 状态机。生成的头文件公开 C ABI。项目无需 Python、ACS SDK 或 STExecEngine。

## C++ 类接口

项目提供公开头文件 `include/ACSPL.hpp` 和 CMake 目标 `ACSPL::ACSPL`。应用添加本项目为子目录后，链接该目标并包含 `ACSPL.hpp`。

| 操作 | 接口 |
|---|---|
| 初始化并清空全部 Buffer | `initialize(max_line_tokens = 128, clock = nullptr)` |
| 添加 Buffer 并读取文件 | `addBuffer(id, path)`，路径为 UTF-8 编码的 `std::string` |
| 编译 | `compileBuffer(id)` 对应 `#C`，`compileProject()` 批量编译 |
| 启动或恢复运行 | `startBuffer(id)` 对应 `#X`，沿用 Buffer 的调试设置 |
| 启动或恢复调试运行 | `debugBuffer(id)` 对应 `#XD`，命中断点时挂起 |
| 挂起或恢复当前执行 | `pauseBuffer(id)` 对应 `#P`，`resumeBuffer(id)` 对应 `RESUME` |
| 执行一个周期 | `RT(id)`，返回状态、可选 PTP 请求和中断次数 |
| 单步 | `stepBuffer(id)` 对应 `#XS`。停止时定位首行，挂起时请求下一周期执行 |
| 设置和查询断点 | `setBreakpoint(id, line)`、`clearBreakpoint(id, line)`、`getBreakpoints(id)`、`getBreakpointPosition(id)` |
| 查询状态、PST 和最近执行行 | `getStatus(id)`、`getProgramState(id)`、`getSourceLine(id)` |
| 查询等待和运行故障 | `isWaiting(id)`、`isTimedWaiting(id)`、`getFault(id)` |
| 读写变量 | `getVariableValue(id, name)`、`setVariableValue(id, name, value)` |
| 清零已停止的 Buffer 的局部变量 | `clearBufferVariables(id)` |
| 停止或停止并取消编译 | `stopBuffer(id)` 对应 `#S`，`resetBuffer(id)` 对应 `#SR` |

| Buffer 状态 | `getStatus(id)` | PST 状态位 |
|---|---|---|
| 未编译 | `Status::not_compiled` | `0x00` |
| 已编译，未执行 | `Status::compiled` | `0x01` (`#COMPILED`) |
| 运行中 | `Status::running` | `0x03` (`#COMPILED`、`#RUN`) |
| 挂起 | `Status::suspended` | `0x07` (`#COMPILED`、`#RUN`、`#SUSPEND`) |

`getProgramState(id)` 返回 PST 位掩码。挂起时 `#RUN` 和 `#SUSPEND` 同时置位，`RT` 以 `suspended` 为准停止推进。状态转换依据 ACSPL+ 参考手册的 PST 表和 Buffer 状态图，并用 SPiiPlus 3.14 模拟器验证。[ACSPL+ 命令与变量参考手册 v3.12，§3.10.9、§6.3.5–6](https://manuals.plus/m/01de08c4e50e4f7ca7a7ae0c4385271574e853f990d9c38abe1beffc28bcf73d)

宿主串行调用接口，每个周期都可调用 `RT(id)`。未注册的编号按未编译处理。未编译、已编译和挂起状态下，`RT` 保持执行位置，返回空运动请求和零次中断。运行中的 `TILL` 和 `WAIT` 保持 `running`，条件满足或计时到期时继续。未启动的 Buffer 第一次单步会按需编译、定位首行并挂起。之后每次单步执行一个周期，执行后再次挂起。如果当前行跨周期等待，可通过后续单步继续推进该行。

`STOP`、`stopBuffer` 和运行故障都使 Buffer 回到 `compiled`，并保留局部变量。运行错误通过 `getFault(id)` 查询。再次启动已编译的 Buffer 会从首个执行单元开始。`resetBuffer` 保留源码并释放编译结果及局部变量。`startBuffer`、`debugBuffer` 和 `stepBuffer` 可按需编译。

按 SPiiPlus 3.14 模拟器的行为，Buffer 首次通过 `#X` 运行时忽略已设置的断点。执行 `#XD` 后，该 Buffer 的断点保持启用，后续 `#X` 也会在断点处挂起。`#S` 和 `#SR` 保留此设置。

`enableBuffer`、`disableBuffer` 和 `isBufferEnabled` 控制本项目的宿主执行许可。新增 Buffer 默认允许执行。关闭许可会挂起正在运行的 Buffer，重新允许后可显式恢复。`Test::classDemo()` 演示两个 Buffer 的独立状态、等待输入、断点单步及复位。

## Demo 和测试入口

Demo、性能采样和原生回归用例统一定义在 `tests/Test.h` 和 `tests/Test.cpp`，与 CLI 共用 `acspl` 可执行文件。打开 `tests/main.cpp`，按调用旁的中文说明选择测试，只保留一条 `return Test::...();`，然后重新构建并无参数运行。默认选择 `Test::lineTiming()`。带参数时由 `src/cli.cpp` 处理原有命令。

测试只链接一次静态库目标 `ACSPL::ACSPL`，运行时加载 `tests/` 下的 `.prg`。改动脚本后可直接重新运行测试。也可以用 `acspl test-bus`、`acspl test-load` 或 `acspl test-runtime` 单独运行总线、负载计时和运行时回归。固件需要的原生 C 接口仍可通过 `acspl compile` 生成。

`acspl test-nesting` 加载 `tests/mixed_nesting.prg`，验证多层 WHILE、IF/ELSEIF/ELSE 与嵌套 FUNdemo 调用混合执行，并检查各分支命中数及最终累计值。

`acspl test-nesting`、`acspl test-host` 和 `acspl test-block` 会打印每次 RT 调用所执行的源码行，以及结束时的实际值、预期值和通过状态。BLOCK 用例对照三行普通赋值和同样三条放进一个 BLOCK 的赋值，检查后者一次调用便全部完成。

## 快速开始

需要 CMake 3.20+ 和 C++17 编译器。在 PowerShell 中使用 Visual Studio 的 C++ 工具链：

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

.\build\Release\acspl.exe check tests/demo.prg
.\build\Release\acspl.exe compile tests/demo.prg build/generated
.\build\Release\acspl.exe run tests/demo.prg --set ready=1 --set gain=3 --set feedback=4
.\build\Release\acspl.exe debug tests/demo.prg
.\build\Release\acspl.exe
```

如果使用 Ninja 等单配置生成器，可在配置时指定 `-DCMAKE_BUILD_TYPE=Release`，可执行文件在 `build/` 下。Linux 上也可以直接用 Make：

```sh
make test
make demo
make bench
```

CLI 的 `check` 检查词法、语法、变量和控制块，错误带源码行号。它无法预知依赖运行时输入的除零或整数越界。`run` 打印每周期状态和最终变量，退出码 0 表示完成、1 表示错误、2 表示等待输入、3 表示达到周期上限。默认上限为 10000，可用 `--max-ticks N` 修改。

可以在调试器里运行以下命令，先看到程序在第 4 行等待，再修改模拟输入，从原命令继续执行：

```text
break 7
continue
print sample
set ready 1
set gain 3
set feedback 4
continue
where
step
vars
continue
quit
```

断点在执行该源码行之前暂停。第 7 行单步会输出 `PTP axis=0 target=14`。调试器也支持 `list`、`delete LINE` 和 `help`。单步按周期执行，同一行的 `TILL` 仍可暂停并从该命令恢复。C++ 总线 Demo 在第 0、1 周期模拟等待，从第 2 周期给出就绪输入，执行到 `STOP` 后回到 `compiled`。

交叉编译分两步。在开发机运行 `acspl compile your.prg generated`，再用目标 C++17 工具链编译生成的 `acspl.cpp`，并把生成目录加入头文件路径。C 和 C++ 总线模块均可包含 `acspl.h`。为了与主机执行器保持一致，请保留 IEEE 浮点语义和逐步舍入，例如 GCC 或 Clang 使用 `-O2 -fno-fast-math -ffp-contract=off`。程序变更后重新生成、编译并链接。当前每个生成库包含一个静态程序，可为同一程序建立多个独立上下文。

## 在总线线程调用

```c
static ACSPL_Context ctx;
/* 初始化阶段 */
ACSPL_Init(&ctx, monotonic_clock_ns, script_budget_ns);
/* 每次总线回调，在输入采样之后执行 */
ctx.vars[ACSPL_VAR_READY] = input_ready;
ctx.vars[ACSPL_VAR_FEEDBACK] = measured_position;
ACSPL_Status status = ACSPL_RT(&ctx);
/* status != ACSPL_FAULT 时，宿主读取本周期输出，按自身策略提交 */
```

变量名映射到生成头文件中的数字槽位。上述变量来自 demo.prg。输入和输出的映射由宿主指定。每个上下文由一个线程独占，其他线程通过宿主的周期快照交换数据。ACSPL_Init 清零变量和状态，可在停用时重启。变量池初值为零。宿主写 INT 槽时应提供有符号 32 位范围内的整数。

调用一次最多运行一个执行单元，即一个普通源码行或一个 `BLOCK...END` 块。单元内的命令按顺序执行，共享当前变量值。IF 条件、执行到的 ELSE 或结构 END 各占一次调用，WHILE 的 END 将下次位置设为条件行。空行、注释、声明不占周期。TILL 条件为假时返回 `ACSPL_WAITING`，下次从该条件恢复。WAIT 对毫秒表达式求值一次，之后每次调用检查是否到期，RT 中不会睡眠。可传入宿主单调纳秒时钟，默认使用系统单调时钟。生成接口的周期结果中，`STOP` 返回 `ACSPL_DONE`，执行到末尾且未执行 `STOP` 返回 `ACSPL_FAULT` 并记录错误 3114。`ACSPL_DONE` 和 `ACSPL_FAULT` 保持到重新初始化。`source_line` 从 1 起算，正常执行时是执行单元的首行，发生数值故障时是出错命令的实际源码行。

PTP 生成本周期的一次运动请求（axis 和 target）。每个执行单元最多一个 PTP。宿主在该次调用返回后消费 move_count 和 move，随后由宿主轨迹模块决定是否接纳请求。它没有内置轴使能、轨迹规划、反馈闭环和 EtherCAT 主站。等待运动结束可让宿主提供完成标志供 TILL 读取。`Test::busDemo()` 演示接口与输入输出，只打印模拟请求。

## 4 kHz 调度和预算

250 µs 是整个总线回调的周期。script_budget_ns 应从整周期中扣除总线收发、轨迹、其他任务和余量后确定。实时路径执行有界的原生表达式，不查名字、不解析文本、不分配内存、不加锁，也不调用驱动。WHILE 跨周期推进。编译器默认普通源码行或整个 BLOCK 上限 128 个词法单元，允许用 --max-line-tokens 修改。这个限制约束单元规模。

clock_ns 应由宿主提供，使用实时线程可调用的单调纳秒时钟。传 NULL、0 可关闭测时。传有效时钟、0 可仅观察耗时。last_ns 和 peak_ns 覆盖该次 step 调用及计时边界附近的工作。超出指定预算会在该行返回后锁存 ACSPL_FAULT / ACSPL_OVERRUN，先前完成的赋值仍在上下文中。数值故障优先记录。宿主应在成功返回后发布输出，并定义故障时的输出策略。此监测无法中途抢占一行，也不涵盖其余总线回调。4 kHz 硬实时能力须在目标机和真实负载下验证。

`Test::lineTiming(buffer_file)` 根据执行过程中实际访问的源码行输出耗时。入口在 `tests/main.cpp` 中默认载入 `tests/timing.prg`，也可以执行 `acspl bench PATH` 指定文件。可增删语句，计时工具按实际控制流运行到结束。示例中的长行压测允许最多 4096 个词法单元。模拟周期为 1 ms，最多运行 1024 个周期。遇到 TILL，计时 Demo 会模拟宿主置位脚本的 READY 输入。

测试通过 `addBuffer(id, path)` 加载两个 Buffer 文件，通过 `compileProject` 统一编译并检查两者。先完整运行计时 Buffer 20 轮预热，再运行 1000 轮采样。各轮复用编译结果，清零局部变量后从第一条语句执行到 STOP。每次 `ACSPL::RT` 独立计时，文件读取、编译、变量初始化、宿主输入和状态检查在计时区间外。采样完成后按实际周期和源码行输出单次调用的平均值、p50、p99 和最大值，单位为 ns。极短调用可能低于系统时钟的采样分辨率。`Test::loadTiming()` 使用同一个库接口测量一行 10 条语句。`make demo` 和 `make bench` 均运行当前选择的入口。整周期抖动需在实际总线回调两端另行测量。

## 语法范围

| 功能 | 写法 |
|---|---|
| 声明 | INT x, n 或 REAL y，变量先声明后使用，大小写不敏感 |
| 数组、结构体 | `REAL matrix(2)(3)`、`matrix(i)(j)`、`STRUCT 名称 { … }`、`实例.字段` |
| 表达式 | 十进制常数、括号、一元正负、加减乘除、=、<>、<、>、<=、>= |
| 赋值 | x = expression，同一行以分号分隔，感叹号引出行尾注释 |
| 合并多行 | `BLOCK` 和对应的 `END` 各占一行，块内语句属于同一执行单元 |
| 控制流 | IF expr / ELSEIF expr / ELSE / END、WHILE expr / END，结构关键字独占一行 |
| 子程序与跳转 | `label:`、`CALL label`、`RET`、`GOTO label`，目标限同一 Buffer |
| 等待和停止 | `TILL expr`、`WAIT 毫秒表达式`、`STOP` |
| 数值函数 | `ABS(x)`、`SQRT(x)`，以及项目扩展示例 `SQUARE(x)`、`MAX2(a,b)` |
| 系统变量 | 只读 `TIME`，单位 ms，同一周期内取值一致 |
| 宿主事件 | `INTERRUPT`，通过本周期结果向宿主交付次数 |
| 运动请求 | `PTP 轴号, 目标`、`PTP/r 轴号, 位移`、`PTP/v 轴号, 目标, 速度`，支持组合 `/r/v`，轴号为 0 至 63 的整数字面量 |
| 轴使能 | 单轴 `ENABLE 轴号`，由绑定的外部驱动实现 |

BLOCK 支持赋值、TILL、WAIT、STOP 和最多一个 PTP。块可放在外层 IF 或 WHILE 内，当前子集不支持在块内嵌套 IF、WHILE 或其他 BLOCK。块内的 TILL 和 WAIT 可以跨周期等待，等待前的命令不会重跑。断点设在 BLOCK 首行。下面的块在一个周期内依次完成两次赋值，结果为 14。另见 `tests/block_demo.prg` 中带等待和运动请求的例子。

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
| `functions.def` | 注册大写脚本名、参数个数和桥接函数，例如 `ACSPL_EXTERNAL_FUNCTION(FUNDEMO2, 1, acspl_ext_fundemo2)` |

重新构建后，脚本可调用 `FUNdemo1()`、`FUNdemo2(7)`、`FUNdemo3(9, 4)`，依次得到 10、14、5。零参数时 `args` 为 `nullptr`，其他调用按顺序从 `args[0]` 开始读取。编译器检查参数个数，运行时检查返回值是否有限。原生输出声明用到的桥接符号，交叉编译时将实现文件一并链接。运行 `acspl test-host` 验证三个示例。

标准单轴 `ENABLE` 通过 `ACSPL.hpp` 中的 `acspl::host::setEnableHandler` 绑定驱动，驱动返回 0 表示成功。

## 兼容基线

项目以 ACS SPiiPlus ADK 3.13.01 的语言和命令参考为对照。目前可运行 `acspl test-compat` 验证以下能力。相同脚本在 `tests/compatibility.prg`。

- 数组下标从 0 开始，支持用表达式访问多个维度。越界或非整数下标触发运行故障。结构体支持 Buffer 内定义的 INT、REAL 和数组字段，以及单个实例的点号访问。
- `CALL/RET` 支持同 Buffer 前向标签、嵌套调用及返回到同一行后续命令。调用深度最多 32。标签限 Buffer 层级。
- `TIME` 使用宿主单调时钟。类接口起点为控制器对象创建或 `initialize`，生成的 C 接口起点为 `ACSPL_Init`。这是本地运行时的时钟起点。
- `INTERRUPT` 返回当周期事件计数，由宿主消费。`PTP/r/v` 返回相对位移和速度参数，由宿主运动模块执行。

完整兼容仍需全局和持久化变量、完整 STRUCT 与脚本函数、其他系统变量、自动事件例程 `ON…RET`，以及其余运动命令、多轴轴组和 `/e`、`/w`、`/f` 等开关。真实控制器行为须使用对应硬件或厂商模拟器进行对照。

表达式按 binary64 运算，比较返回 0 或 1。INT 赋值向零截断后检查 int32 范围。除零、非有限结果或整数越界会锁存 ACSPL_NUMERIC。错误行之前以及同一行内先前已执行的赋值保留。编译错误报告源码行号。此版本未覆盖完整厂商方言，例如系统变量、数组、LINE/XSEG、ON 中断及多程序缓冲区调度。

## 文件

`src/` 包含编译器、主机运行时和 CLI。`templates/` 提供原生运行时骨架。`generated/` 是可以直接链接的 Demo 生成结果。`tests/` 包含统一测试入口、Demo 与计时脚本，以及 CLI 回归检查。
