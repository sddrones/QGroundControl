# 加快 QGroundControl 构建速度

## 1. 使用编译缓存（强烈推荐，增量构建效果明显）

项目支持 **ccache**（Linux/macOS）和 **sccache**（Windows 推荐）。未命中缓存时第一次会稍慢，之后相同编译会直接走缓存，增量构建会快很多。

### Windows：安装 sccache

- **winget**（推荐）：
  ```powershell
  winget install Mozilla.sccache
  ```
- 或从 [sccache 发布页](https://github.com/mozilla/sccache/releases) 下载，解压后将目录加入 PATH。

安装后**重新配置**一次（让 CMake 检测到 launcher），再构建：

```powershell
cd D:\Work\QGroundControl
cmake -B output/QGC-Debug -DCMAKE_BUILD_TYPE=Debug -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -G Ninja -DCMAKE_C_COMPILER="D:/Qt/Tools/mingw1310_64/bin/gcc.exe" -DCMAKE_CXX_COMPILER="D:/Qt/Tools/mingw1310_64/bin/g++.exe"
cmake --build output/QGC-Debug -j12
```

若配置时出现 `QGC: Using sccache (...)` 即表示已启用。

### Linux / macOS：使用 ccache

多数发行版：`sudo apt install ccache` 或 `brew install ccache`，保证在 PATH 中后重新配置即可。

---

## 2. 并行数：-j

- 已使用 `-j12` 时，若 CPU 核心更多可改为 `-j16` 等。
- 不写数字则 Ninja 会用默认并行数：`cmake --build output/QGC-Debug -j`。

---

## 3. 少编不需要的模块（按需）

在**首次配置**时关闭不需要的选项，可减少编译量：

```powershell
# 示例：关闭测试、3D 视图等（按需选用）
cmake -B output/QGC-Debug \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" \
  -G Ninja \
  -DQGC_BUILD_TESTING=OFF \
  -DQGC_VIEWER3D=OFF
```

常用选项（见 `cmake/CustomOptions.cmake`）：

| 选项 | 说明 |
|------|------|
| `QGC_BUILD_TESTING=OFF` | 不编测试，减少目标数 |
| `QGC_VIEWER3D=OFF` | 不需要 3D 视图时可关 |
| `QGC_USE_CACHE=ON` | 启用 ccache/sccache（默认 ON） |

---

## 4. 其他建议

- **构建目录放在 SSD 上**，可明显缩短 I/O 时间。
- **尽量做增量构建**：只改少量文件时直接 `cmake --build output/QGC-Debug -j12`，不要每次删掉构建目录。
- **Release 构建**：若不需要调试，用 Release 会更快跑，且链接时优化可能略快；编译时间不一定更短。

---

## 5. Unity Build（高级，可选）

在 `cmake/Toolchain.cmake` 中可启用 Unity Build，把多个源文件合并编译，减少编译单元数，可能加快全量编译，但会占用更多内存且可能与 `CMAKE_EXPORT_COMPILE_COMMANDS` 冲突，仅建议在确认无问题后再开：

```cmake
# 取消注释（需自行评估）
# set(CMAKE_UNITY_BUILD ON)
# set(CMAKE_UNITY_BUILD_BATCH_SIZE 8)
```

---

**总结**：在 Windows 上安装 **sccache** 并重新配置一次，之后日常用 `cmake --build output/QGC-Debug -j12` 做增量构建，通常能明显感到变快。

---

- **[提前发现构建风险：分析与检查](build-risk-and-analysis.md)**：不跑完整 build 也能发现大部分问题（静态分析、只编译不链接、已知风险清单）。
