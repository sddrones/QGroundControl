# Qt Creator 构建卡顿说明

## 现象 A：卡在 glob 重扫（已修复）

```text
[0/2 0.0/sec] Re-checking globbed directories...
```

**原因**：`file(GLOB … CONFIGURE_DEPENDS)` 让 Ninja 每次构建前重扫目录。  
**仓库修复**：GPS / gstqml6gl 已改为显式源文件列表。重新 **Run CMake** 后不应再出现该行。

---

## 现象 B：已进入编译仍显示「(未响应)」（你当前的情况）

```text
[1/211] Automatic MOC ...
[4/209] Building CXX object ... qrc_json_mission_manager.cpp.obj
```

说明 glob 已通过，卡顿发生在 **并行编译 + Qt Creator 解析 MSVC 输出** 阶段。首次全量构建会持续较久，但 UI 不应长期完全无响应。

### 主要原因

| 因素 | 说明 |
|------|------|
| **MSVC 中文 `/showIncludes` 输出** | 每个头文件一行 `注意: 包含文件:`，编译输出面板暴增，Qt Creator 解析线程拖死 UI |
| **并行度过高** | `ACTIVATE_MULTITHREADED_COMPILATION` 占满 CPU，Windows 认为主线程无响应 |
| **sccache 包装 cl.exe** | Ninja 无法过滤经 sccache 转发的 `/showIncludes` 行，编译输出暴增，**这是 Qt Creator 首次全量构建卡死的最常见原因** |
| **构建目录在源码树 `build/`** | 5 万+ 生成文件，clangd / 索引与编译争用磁盘 |
| **Configure 很慢** | 全量重配 CMake 可达 1–2 分钟，期间 Qt Creator 也会像卡死 |

### 仓库内已做改进（需重新 Run CMake）

- **`VSLANG=1033`**：经 `CMAKE_RULE_LAUNCH_COMPILE` 注入，强制 cl.exe 英文诊断（利于输出解析）
- **限制 Ninja 并行度**：`QGC_WINDOWS_BUILD_PARALLEL`（默认 ON），`CMAKE_BUILD_PARALLEL_LEVEL ≈ CPU-2`
- **Windows 默认 `QGC_USE_CACHE=OFF`**；若 CMake 变量里仍有 `CMAKE_CXX_COMPILER_LAUNCHER=sccache`，请**删除该变量**后 Run CMake
- **预设 `windows-qtcreator-release`**：关闭 sccache、`binaryDir` 在 `output/`，并行 `-j 8`

---

## Qt Creator 推荐设置（按优先级）

### 1. 重新 Run CMake（应用上述 CMake 改动）

**Projects → Build → Run CMake**

### 2. 使用 IDE 友好预设（推荐）

**Projects → Build Settings → CMake Presets** 选 **`windows-qtcreator-release`**，或手动：

| 变量 | 建议值 |
|------|--------|
| `CMAKE_CXX_COMPILER_LAUNCHER` | *(留空，禁用 sccache)* |
| `CMAKE_BUILD_PARALLEL_LEVEL` | `6`–`8`（按 CPU 调整） |
| `QGC_USE_CACHE` | `OFF` |
| **Build Directory** | `D:\Work\QGroundControl\output\QtCreator-MSVC-Release` |

### 3. 限制 Qt Creator 构建并行

**Projects → Build Settings → Build Steps → Build**：

- 取消勾选 **“并行构建”**，或把 job 数改为 **6–8**（不要等于逻辑核心数）

与 CMake 的 `CMAKE_BUILD_PARALLEL_LEVEL` 二选一即可，避免 `-j` 被设得过大。

### 4. 构建环境变量（若仍见中文 “注意: 包含文件”）

**Projects → Build Settings → Build Environment**，添加：

```text
VSLANG=1033
```

### 5. 减轻语言服务与索引

- **Edit → Preferences → CMake**：关闭 **Autorun CMake**
- **Edit → Preferences → C++ → Clangd**：构建期间可暂时关闭 **Use clangd** 做对比
- 将 `build/`、`output/` 加入 Windows Defender **排除项**

### 6. 编译输出面板

- 构建时不要展开 **Compile Output** 里海量 include 行
- **Edit → Preferences → Build & Run → General**：可尝试关闭与编译输出解析相关的实验项（视 Qt Creator 版本而定）

---

## 验证是否改善

命令行（构建目录换成你的）：

```powershell
cmake -S D:\Work\QGroundControl -B D:\Work\QGroundControl\output\QtCreator-MSVC-Release --preset windows-qtcreator-release
cmake --build D:\Work\QGroundControl\output\QtCreator-MSVC-Release --parallel 8
```

- 开头**没有** `Re-checking globbed directories...`
- cl.exe 输出为 **英文** `Note: including file:`（不是 `注意: 包含文件`）
- Qt Creator 构建时标题栏 **(未响应)** 仅偶尔出现、几十秒内恢复

---

## 若仍长时间无响应

1. 任务管理器看 `cl.exe` / `ninja.exe` **是否有 CPU**；若为 0% 很久，可能是死锁或杀软扫描，而非“正常慢编译”。  
2. 删除当前 `build/Desktop_Qt_*` 目录，改用 `output/` 下新目录并 **Run CMake**。  
3. 在 Qt Creator **General Messages** 查看 Configure 是否超过 2 分钟；若是，先单独 Run CMake，完成后再点构建。  
4. 需要完整日志时，用终端 `cmake --build ... -v` 构建，IDE 仅用于编辑。
