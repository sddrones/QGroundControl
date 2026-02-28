# Qt Creator Kit 配置完整指南

## 📋 当前问题

从您的截图看到：
- ❌ **CMake generator** 设置为 `Ninja`（应该改为 `Visual Studio 17 2022`）
- ⚠️ **CMake Configuration** 显示 `Window-debug`（应该是 `windows-debug`）

**⚠️ 重要提醒**：如果看到错误 "kit: Android Debug (CMake preset)"，说明选择了错误的 Kit！必须选择 Windows Desktop Kit，而不是 Android Kit。详见 [FIX_WRONG_KIT.md](FIX_WRONG_KIT.md)。

## ✅ 完整配置步骤

### 步骤 1：配置 Kit 基本信息

1. **打开 Kit 配置**：
   - **Tools → Options → Kits**
   - 选择您要使用的 Kit（或创建新 Kit）

2. **配置 Kit 基本信息**：
   - **Name**: `Qt 6.10.1 MSVC x64`（或您喜欢的名称）
   - **Device**: `Desktop`
   - **Compiler**: 选择 **MSVC 2022 (x64)** 或 **MSVC 2022 (amd64)**
   - **Qt version**: 选择 **Qt 6.10.1 MinGW**（`D:\Qt\6.10.1\mingw_64`）
   - **CMake**: 选择 **System CMake**（`C:\Program Files\CMake\bin\cmake.exe`）
   - **Debugger**: 自动检测或选择 **CDB**（Windows Debugger）

### 步骤 2：配置 CMake Generator（重要！）

1. **在 Kit 配置中**：
   - 点击 **CMake** 部分
   - 找到 **CMake generator** 下拉菜单
   - 点击 **Change...** 按钮

2. **修改生成器**：
   - 从 `Ninja` 改为 **`Visual Studio 17 2022`**
   - 如果下拉菜单中没有，选择 **Custom**，然后输入：`Visual Studio 17 2022`
   - 点击 **OK**

### 步骤 3：配置 CMake Configuration

1. **在同一个 CMake 配置对话框中**：
   - 找到 **CMake Configuration** 部分
   - 点击 **Change...** 按钮

2. **使用 CMake Preset（推荐）**：
   - 如果看到 **CMake Presets** 选项，选择 **`windows-debug`**
   - 这会自动设置所有正确的参数

3. **或者手动配置 Initial Configuration**：
   - 在 **Initial Configuration** 文本框中，**清空**所有内容
   - 添加以下内容：
     ```
     -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -DCMAKE_BUILD_TYPE=Debug
     ```

4. **或者使用 CMake Variables**：
   - 在 **CMake Variables** 表格中，确保有以下变量：
     - **Name**: `CMAKE_GENERATOR`，**Value**: `Visual Studio 17 2022`
     - **Name**: `CMAKE_GENERATOR_PLATFORM`，**Value**: `x64`
     - **Name**: `CMAKE_PREFIX_PATH`，**Value**: `D:/Qt/6.10.1/mingw_64`
     - **Name**: `CMAKE_BUILD_TYPE`，**Value**: `Debug`
   - **删除**以下变量（如果存在）：
     - ❌ `CMAKE_TOOLCHAIN_FILE`
     - ❌ `ANDROID_ABI`
     - ❌ `ANDROID_PLATFORM`
     - ❌ `ANDROID_NDK`

5. **点击 OK** 保存配置

### 步骤 4：配置项目级别的 CMake 设置

1. **打开项目**：
   - **Projects** 面板（左侧）
   - 选择 **Build Settings**

2. **设置构建目录**：
   - **Build Directory**: `D:\Work\QGroundControl\output\QGC-Debug`

3. **配置 CMake**：
   - 在 **CMake** 部分
   - 如果支持 **CMake Presets**，选择 **`windows-debug`**
   - 如果不支持，按照步骤 3 的方法配置

4. **点击 Run CMake** 或 **Re-configure with Initial Parameters**

### 步骤 5：验证配置

配置完成后，在 **General Messages** 面板中应该看到：

- ✅ `-- The C compiler identification is MSVC`
- ✅ `-- The CXX compiler identification is MSVC`
- ✅ `-- Generator: Visual Studio 17 2022`
- ✅ `Auto-detected Qt prefix: D:/Qt/6.10.1/mingw_64`
- ✅ `-- Configuring done`
- ✅ `-- Generating done`
- ❌ **不应该看到**：
  - `Could not find toolchain file`
  - `Ninja` 相关错误
  - `Android` 相关变量

## 🎯 推荐方法：使用 CMake Presets

最简单的方法是使用项目已配置的 CMake Presets：

### 在项目级别使用 Preset

1. **Projects → Build Settings**
2. 找到 **CMake Presets** 下拉菜单
3. 选择 **`windows-debug`**
4. 这会自动设置：
   - ✅ `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
   - ✅ `CMAKE_BUILD_TYPE` = `Debug`
   - ✅ `CMAKE_GENERATOR` = `Visual Studio 17 2022`
   - ✅ `CMAKE_GENERATOR_PLATFORM` = `x64`
   - ✅ `binaryDir` = `output/QGC-Debug`

### 在 Kit 级别使用 Preset

1. **Tools → Options → Kits**
2. 选择您的 Kit
3. **CMake → CMake Configuration → Change...**
4. 如果看到 **CMake Presets** 选项，选择 **`windows-debug`**

## 🔧 详细配置截图说明

### Kit CMake Configuration 对话框

根据您的截图，需要修改的地方：

1. **CMake generator**：
   - 当前：`Ninja`
   - 应该改为：`Visual Studio 17 2022`
   - 操作：点击 **Change...** 按钮，选择或输入 `Visual Studio 17 2022`

2. **CMake Configuration**：
   - 当前显示：`-DQTC_CMAKE_PRESET:INTERNAL=Window-debug`
   - 注意：`Window-debug` 可能是拼写错误，应该是 `windows-debug`
   - 操作：点击 **Change...** 按钮，选择 **`windows-debug`** preset

## ⚠️ 常见问题

### 问题 1：找不到 Visual Studio 17 2022 生成器

**解决方案**：
- 确保已安装 Visual Studio 2022 Build Tools 或 Visual Studio 2022
- 确保安装了 "Desktop development with C++" 工作负载
- 在 CMake Configuration 中手动输入：`-G "Visual Studio 17 2022" -A x64`

### 问题 2：Qt Creator 仍然使用 Ninja

**解决方案**：
- 在 **Kit** 级别设置 CMake generator（不是项目级别）
- 删除项目构建目录，重新配置
- 检查是否有其他 Kit 被选中

### 问题 3：CMAKE_PREFIX_PATH 仍然为空

**解决方案**：
- 在 **CMake Variables** 中明确设置：`CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
- 不要使用 `%{Qt:QT_INSTALL_PREFIX}` 变量
- 使用绝对路径（使用 `/` 而不是 `\`）

### 问题 4：仍然看到 Android 配置变量

**解决方案**：
- 在 **CMake Variables** 中删除所有 `ANDROID_*` 变量
- 确保选择的 Kit 是 **Desktop** 设备，不是 Android 设备

## 📝 配置检查清单

配置完成后，检查以下项目：

- [ ] Kit 的 **CMake generator** 设置为 `Visual Studio 17 2022`
- [ ] Kit 的 **Qt version** 指向 `D:\Qt\6.10.1\mingw_64`
- [ ] Kit 的 **Compiler** 是 MSVC 2022 (x64)
- [ ] 项目 **Build Directory** 是 `D:\Work\QGroundControl\output\QGC-Debug`
- [ ] **CMake Variables** 中有 `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
- [ ] **CMake Variables** 中没有 `CMAKE_TOOLCHAIN_FILE`
- [ ] **CMake Variables** 中没有 `ANDROID_*` 变量
- [ ] CMake 配置成功，没有错误

## 🚀 下一步

配置完成后：

1. **构建项目**：
   - 点击 **构建按钮**（锤子图标）或按 `Ctrl+B`
   - 或使用菜单：**Build → Build All**

2. **运行项目**：
   - 点击 **运行按钮**（绿色播放图标）或按 `Ctrl+R`
   - 可执行文件位置：`D:\Work\QGroundControl\output\QGC-Debug\Debug\QGroundControl.exe`

## 📚 参考文档

- [CMakePresets.json](CMakePresets.json) - 项目预设配置
- [QT_CREATOR_FIX_STEPS.md](QT_CREATOR_FIX_STEPS.md) - 详细修复步骤
- [BUILD_OUTPUT_LOCATION.md](BUILD_OUTPUT_LOCATION.md) - 构建输出位置说明
