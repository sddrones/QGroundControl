# 提前发现构建风险：分析与检查

在本地做一次完整 build 很耗时。通过**静态分析、只编译不链接、已知风险清单**，可以在不跑完整链接的情况下尽早发现大部分问题。

---

## 1. 静态分析（不跑完整 build）

### 1.1 生成 compile_commands.json（只需一次）

CMake 配置时会生成 `compile_commands.json`，供 clang-tidy 等工具使用。**只需配置，不必完整构建**：

```powershell
# Windows（使用你的实际构建目录）
cd D:\Work\QGroundControl
cmake -B output/QGC-Debug -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -G Ninja -DCMAKE_C_COMPILER="D:/Qt/Tools/mingw1310_64/bin/gcc.exe" -DCMAKE_CXX_COMPILER="D:/Qt/Tools/mingw1310_64/bin/g++.exe"
# 配置完成后 output/QGC-Debug/compile_commands.json 已生成
```

项目已默认开启 `CMAKE_EXPORT_COMPILE_COMMANDS ON`，无需额外选项。

### 1.2 使用现有脚本（Linux / WSL / Git Bash）

在 **Bash 环境**（Linux、WSL、或 Git Bash）下：

```bash
# 指定你的构建目录（否则默认找 build/）
./tools/analyze.sh -b output/QGC-Debug

# 只分析变更文件（相对 master）
./tools/analyze.sh -b output/QGC-Debug

# 分析整个目录
./tools/analyze.sh -b output/QGC-Debug --all

# 用 cppcheck（不依赖 compile_commands.json）
./tools/analyze.sh -b output/QGC-Debug --tool cppcheck --all
```

| 工具 | 作用 | 是否需要先 configure |
|------|------|------------------------|
| **clang-tidy** | C++ 静态分析、潜在 bug、风格 | 需要（compile_commands.json） |
| **cppcheck** | C++ 静态分析、不依赖编译库 | 不需要 |
| **clang-format** | 代码格式检查/修复 | 不需要 |
| **qmllint** | QML 语法/规范 | 不需要 |

### 1.3 Windows 上不用 Bash 时的做法

若不用 WSL/Git Bash，可在 **PowerShell** 里手动跑：

- **cppcheck**（先安装 [Cppcheck](https://github.com/danmar/cppcheck/releases) 并加入 PATH）：
  ```powershell
  cppcheck --enable=warning,style,performance,portability --std=c++20 ^
    --suppress=missingIncludeSystem --inline-suppr ^
    -I D:\Qt\6.10.1\mingw_64\include ^
    -I D:\Work\QGroundControl\src ^
    src/AnalyzeView src/Viewer3D
  ```
- **clang-tidy**：需有 `compile_commands.json`，用 VS Code / CLion 等配置 “clang-tidy + compile_commands” 即可在编辑时看到结果，无需完整 build。

---

## 2. 只编译不链接（快速发现编译错误）

链接阶段最耗时，且很多错误是“未定义引用”。**只编译不链接**可以快速发现纯编译错误（语法、缺少头文件、类型错误等）：

```powershell
# 只编译主程序目标，不链接（Ninja）
cd D:\Work\QGroundControl
cmake --build output/QGC-Debug -j12 --target QGroundControl 2>&1 | Select-String -Pattern "error:"
# 或直接看完整输出
cmake --build output/QGC-Debug -j12 --target QGroundControl
```

若只改了一个子目录，可只编该库目标，例如：

```powershell
cmake --build output/QGC-Debug -j12 --target AnalyzeViewModule
```

这样可以在**不跑完链接**的情况下，尽早发现编译期错误。

---

## 3. 已知构建风险清单（平台/配置相关）

以下问题已在项目中通过 CMake/脚本处理过，若你改构建方式或环境，可能再次出现。**改 CMake、工具链或依赖后，可对照此清单检查。**

### 3.1 Windows MinGW + GStreamer

- **现象**：链接报 `multiple definition of _assert/_wassert`，或 `undefined reference to std::__cxx11::basic_string::_M_replace_cold`、`__emutls_v.*`、`std::__throw_bad_array_new_length`。
- **原因**：Qt 自带的 MinGW 与 GStreamer 自带的 MinGW 运行时混用，或 libstdc++ 链接顺序不对。
- **当前处理**：`cmake/platform/Windows.cmake` 中已：
  - 用 `-L` 优先使用 Qt MinGW 的 `x86_64-w64-mingw32/lib`
  - 用 `find_library` 显式链接该目录下的 `libstdc++.a`、`libgcc.a`、`libmingwex.a`、`libmingw32.a`
  - 使用 `--start-group` / `--end-group` 包裹链接，避免顺序导致未定义引用
- **你需要注意**：不要同时把 GStreamer 的 `lib` 目录放在链接搜索路径最前；若改用 MSVC 构建 GStreamer，则不再有 MinGW 混用问题。

### 3.2 Windows MinGW 下不要链接 libssp

- **现象**：`cannot find -lssp`。
- **原因**：Qt 提供的 MinGW 工具链未必包含 libssp。
- **当前处理**：已不在 `Windows.cmake` 中链接 `ssp`；若仍出现 `__stack_chk_*` 未定义，再考虑对个别目标关栈保护或单独提供 libssp。

### 3.3 PkgConfig / GStreamer 路径（Windows）

- **现象**：找不到 GStreamer 或找到错误版本。
- **处理**：设置 `GStreamer_ROOT_DIR` 或环境变量 `GSTREAMER_1_0_ROOT_MINGW_X86_64` 指向 MinGW 版 GStreamer 根目录；确保该目录下存在 `bin`、`lib`、`include`。

### 3.4 其他平台

- **Linux**：优先用系统自带的 GStreamer 和 Qt，一般无 MinGW 混用问题。
- **macOS**：若用 GStreamer framework，注意 `FindGStreamer.cmake` 中的路径与 `GStreamer_USE_FRAMEWORK`。

---

## 4. 推荐工作流：在“完整 build”前先做这些

1. **改 C++ 后**
   - 若有 Bash：`./tools/analyze.sh -b output/QGC-Debug`（或 `--all`）。
   - 或用 cppcheck / 编辑器里的 clang-tidy 扫一遍。
   - 再跑一次 `cmake --build output/QGC-Debug -j12 --target <你改的库或 QGroundControl>`，看是否只剩链接阶段错误。
2. **改 CMake / 工具链 / 依赖后**
   - 对照上面 **§3 已知构建风险清单** 检查是否涉及 MinGW、GStreamer、lib 路径等。
   - 再执行一次完整 `cmake --build output/QGC-Debug -j12`。
3. **改 QML 后**
   - 若有 qmllint：`./tools/analyze.sh -b output/QGC-Debug --tool qmllint` 或对改动的 `.qml` 跑 qmllint。

这样可以在**不每次都跑完整链接**的前提下，把大部分“编译错误”和“已知平台/配置风险”提前发现；真正需要完整 build 时，再跑一次 `cmake --build output/QGC-Debug -j12` 做最终验证。

---

## 5. 相关文档

- [加快构建速度](build-faster.md)（sccache/ccache、并行数、可选模块）
- [tools/README.md](../../tools/README.md)（analyze.sh、format-check 等）
- [.clang-tidy](../../.clang-tidy)（clang-tidy 检查项）
