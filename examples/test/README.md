# examples/test 例程回归

本目录把 [HRAPL 使用手册](../../docs/HRAPL使用手册.md) 的各个功能点拆成独立例程，逐项回归。
每个叶子目录（`<类别>/<例程>/`）只包含两个文件：

- `main.cpp`：宿主测试程序，加载并运行同目录的 `program.pro`，校验变量、日志、故障或宿主接口行为。
- `program.pro`：被测试的 ACSPL 脚本。

需要第二个 Buffer、D-Buffer 或原生驱动的例程，会在 `main.cpp` 运行时把辅助内容写入系统临时目录，
运行结束后由 `TempDir` 自动删除，因此叶子目录仍然保持“一个 cpp + 一个 pro”。

## 与根工程的关系

根工程 `../../CMakeLists.txt` **不引用** `examples/test`，根工程也没有对示例目录做通配扫描。
因此删除整个 `examples/test` 后，下面的快速开始和根工程全部目标仍然可以正常配置和编译：

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\HRAPL_Test.exe
ctest --test-dir build -C Release --output-on-failure
```

本目录自带一个独立的 CMake 测试工程（`CMakeLists.txt`），只在显式运行例程回归时使用。

## 构建并运行全部例程

在项目根目录执行（Windows 的 MinGW 生成器需要把 `mingw32-make.exe` 和 `g++.exe` 所在目录加入 `PATH`）：

```powershell
cmake -S examples/test -B build/test-examples -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/test-examples --parallel 8
ctest --test-dir build/test-examples --output-on-failure --parallel 8
```

Linux 或单配置生成器可以省略 `--config`/生成器参数。也可以只跑某一类：

```powershell
ctest --test-dir build/test-examples -L host_api --output-on-failure
ctest --test-dir build/test-examples -R "negative/disp" --output-on-failure
```

测试工程会通过 `add_subdirectory` 复用根工程的 `HRAPL` 静态库，不复制实现代码。
原生 C 接口例程在测试运行时会调用测试程序内置的 `compile` 生成 `acspl.cpp`/`acspl.h`，
再用构建本测试工程时使用的 C++ 编译器编译生成代码和测试驱动。

## 覆盖对照

手册中全部 68 个 `syntax-N` 小节各有一个 `syntax/sNN_*` 例程（手册中不存在 `syntax-33`、`syntax-72`～`syntax-75`）。
其余表格、宿主接口和限制按主题归类：

| 类别 | 数量 | 覆盖内容 |
|---|---:|---|
| `syntax` | 68 | 手册 `syntax-7`～`syntax-79` 全部现有小节：源码书写、类型作用域、数组/结构体/字符串、数值位表达式、流程控制、Buffer、函数、CLI/原生边界 |
| `numeric` | 24 | 数值函数表 21 项（ABS…MAX2）+ 自有函数 `FUNdemo1/2/3` |
| `arrays` | 9 | AVG、COPY、DSHIFT、FILL、MAX、MAXI、MIN、MINI、SIZEOF |
| `matrix` | 11 | MATRIXADD/SUB/MUL/MULSC/MULEW/DIV/IDENT/TRANS/INV、矩阵复制、六种运算符赋值写法 |
| `display` | 2 | `DISP` 格式化、常用说明符、宽度精度、转义、变量字符串百分号 |
| `axis_commands` | 48 | `axis_commands.def` 的 43 条指令 + CONNECT、MASTER、MPOINT、PROJECTION + 完整轴控脚本 |
| `axis_variables` | 13 | AST、MST、FAULT、MERR、FPOS、RPOS、APOS、TPOS、FVEL、PE、RVEL、MARK、TIME |
| `system_variables` | 12 | PST、MFLAGS、VEL、ACC、DEC、JERK、KDEC、IN、OUT、CTIME、MFLAGS 32 个位名、PST `#AUTO` |
| `functions` | 3 | 方法/引用/普通函数综合例、ENABLE 表达式桥接、数值桥接直接 C++ 调用 |
| `host_api` | 21 | 初始化、AddBuffer/AddDBuffer/DeclareGlobal、单/批量编译、单/批量启动调试单步暂停恢复停止、断点、RT 状态表、等待标志、变量读写、清零、ResetBuffer、ENABLE 回调、按需编译、TIME 起点、词法上限、故障隔离 |
| `cli` | 3 | `run` 退出码、`--set`、`--max-ticks`、`--dbuffer`、`--help` 与错误参数 |
| `native_c` | 6 | 原生 C 接口基础、PTP/INTERRUPT/ON、数值故障与坏状态、缺少 STOP 3114、多上下文、时钟/预算/OVERRUN |
| `negative` | 53 | 手册“不支持”条目和明确错误路径：语法限制、函数/FASTCALL 限制、D-Buffer 限制、GLOBAL 链接冲突、数值域错误、数组/字符串/矩阵/系统位/DISP 错误等 |

共计 **273** 个例程，每个叶子目录都是 `main.cpp` + `program.pro`。

## 公共支撑

- `test_support.hpp`：默认宿主测试工具。`check_program` 运行脚本并比较数值变量与 stdout 片段；
  `check_fault` 核对编译期/运行期故障的行号和原因；`run_case` 运行需要自定义宿主流程的测试。
  它还提供可编程仿真时钟 `SimClock`、标准流捕获 `Capture`、临时目录 `TempDir`、
  CLI 调用封装 `check_cli` 和原生代码生成/编译/运行封装 `check_native`。
- 需要多 Buffer 或 D-Buffer 的 `main.cpp` 在运行期写入临时 `.pro`/`.dbuf`，例如
  `host_api/project_selection_modes`、`syntax/s20_dbuffer_public_declarations`。
- 负向例程的 `program.pro` 故意包含非法写法，预期结果是编译期或运行期故障；
  这些例程的存在不影响根工程编译，因为根工程不会编译 `examples/test` 下的任何文件。

新增例程时，在对应类别下新建目录并放入 `main.cpp` 与 `program.pro` 即可，测试工程会自动发现：
目标名和目标名下的 CTest 用例由目录名生成。编译宏 `ACSPL_TEST_SCRIPT` 指向同目录的 `program.pro`。
