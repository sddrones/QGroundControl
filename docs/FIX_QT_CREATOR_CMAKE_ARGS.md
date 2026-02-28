# 修复 Qt Creator CMake 参数错误

## 🔴 发现的问题

从错误日志中看到：

1. **CMAKE_PREFIX_PATH 设置错误**：
   ```
   "-DCMAKE_PREFIX_PATH:PATH="  (空的！)
   CMAKE_PREFIX_PATH "=D:/Qt/6.10.1/mingw_64"  (错误的语法)
   ```
   - CMake 警告：`Ignoring extra path from command line: "=D:/Qt/6.10.1/mingw_64"`

2. **CMAKE_TOOLCHAIN_FILE 路径错误**：
   ```
   "-DCMAKE_TOOLCHAIN_FILE:FILEPATH=/lib/cmake/Qt6/qt.toolchain.cmake"
   ```
   - 这是一个相对路径（缺少驱动器号），应该是完整路径

3. **生成器问题**：
   - 第一次尝试使用 Ninja，但未找到
   - 应该使用 Visual Studio 17 2022

4. **Android 配置残留**：
   - `"-DANDROID_ABI:STRING=arm64-v8a"` - 不应该出现在 Windows 构建中

## ✅ 解决方案

### 步骤 1：清理 CMake Variables

在 Qt Creator 中：

1. **Projects → Build Settings → CMake**
2. 在 **CMake Variables** 表格中：
   - **删除** `CMAKE_TOOLCHAIN_FILE`（如果存在）
   - **确保** `CMAKE_PREFIX_PATH` 的值是：`D:/Qt/6.10.1/mingw_64`（不是 `%{Qt:QT_INSTALL_PREFIX}`）
   - **删除** 所有 Android 相关的变量（`ANDROID_ABI`, `ANDROID_PLATFORM`, `ANDROID_NDK`）

### 步骤 2：设置生成器

1. 在 **CMake** 部分
2. 点击 **Change** 按钮（在 Configuration 旁边）
3. 在 **Initial Configuration** 中，**删除** 所有内容，然后添加：
   ```
   -G "Visual Studio 17 2022" -A x64
   ```
   或者直接设置为：
   ```
   CMAKE_GENERATOR=Visual Studio 17 2022
   CMAKE_GENERATOR_PLATFORM=x64
   ```

### 步骤 3：清理构建目录

1. **删除** `D:\Work\QGroundControl\output\QGC-Debug` 目录
2. 或者使用 Qt Creator：**Projects → Build Settings → 点击 Build Directory 旁边的文件夹图标 → 删除目录**

### 步骤 4：重新配置

1. 点击 **Run CMake** 或 **Re-configure with Initial Parameters**
2. 查看 **General Messages** 面板，确认没有错误

## 🔧 如果问题仍然存在

### 方法 1：使用 CMake Presets（推荐）

1. **Projects → Build Settings**
2. 找到 **CMake Presets** 下拉菜单
3. 选择 **windows-debug** preset
4. 这会自动设置所有正确的参数

### 方法 2：手动设置所有变量

在 **CMake Variables** 中，确保只有以下变量：

| 变量名 | 值 |
|--------|-----|
| `CMAKE_PREFIX_PATH` | `D:/Qt/6.10.1/mingw_64` |
| `CMAKE_BUILD_TYPE` | `Debug` |
| `CMAKE_GENERATOR` | `Visual Studio 17 2022` |

**不要设置**：
- ❌ `CMAKE_TOOLCHAIN_FILE`
- ❌ `ANDROID_*` 相关变量
- ❌ `CMAKE_C_COMPILER` 和 `CMAKE_CXX_COMPILER`（让 CMake 自动检测）

## 📝 技术说明

Qt Creator 可能从之前的 Android 配置中保留了错误的变量。需要手动清理这些变量，确保只使用 Windows Desktop 构建所需的变量。
