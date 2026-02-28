# 修复错误的 Kit 选择

## 🔴 当前问题

从错误日志看到：
- ❌ **Kit 选择错误**：`Android Debug (CMake preset)`
- ❌ **CMake 并行构建参数错误**：`-j 0`（无效）

## ✅ 解决方案

### 步骤 1：切换到正确的 Kit（最重要！）

1. **打开项目设置**：
   - 点击左侧 **Projects** 图标（或按 `Alt+7`）
   - 或菜单：**Projects → Build Settings**

2. **选择正确的 Kit**：
   - 在 **Kit** 下拉菜单中
   - **不要选择** `Android Debug` 或任何包含 "Android" 的 Kit
   - **选择** Windows Desktop Kit，例如：
     - `Desktop Qt 6.10.1 MSVC2022 64bit`
     - `Qt 6.10.1 MSVC x64`
     - 或任何名称中包含 "Desktop"、"MSVC"、"Windows" 的 Kit

3. **如果没有合适的 Desktop Kit**：
   - 需要创建新的 Kit（见下方步骤）

### 步骤 2：创建 Windows Desktop Kit（如果需要）

如果 Qt Creator 中没有合适的 Windows Desktop Kit：

1. **Tools → Options → Kits**

2. **添加 Qt Version**（如果还没有）：
   - 点击 **Qt Versions** 标签
   - 点击 **Add** 按钮
   - 浏览到：`D:\Qt\6.10.1\mingw_64\bin\qmake.exe`
   - 点击 **Apply**

3. **创建新 Kit**：
   - 点击 **Kits** 标签
   - 点击 **Add** 按钮（或复制现有 Kit）
   - 配置：
     - **Name**: `Qt 6.10.1 MSVC x64`
     - **Device**: `Desktop`
     - **Compiler**: 选择 **MSVC 2022 (x64)** 或 **MSVC 2022 (amd64)**
     - **Qt version**: 选择 **Qt 6.10.1 MinGW**（`D:\Qt\6.10.1\mingw_64`）
     - **CMake**: 选择 **System CMake**（`C:\Program Files\CMake\bin\cmake.exe`）
     - **Debugger**: 自动检测或选择 **CDB**（Windows Debugger）

4. **配置 CMake Generator**：
   - 在 Kit 配置中，点击 **CMake** 部分
   - **CMake generator**: 选择或输入 **`Visual Studio 17 2022`**
   - 点击 **OK**

5. **点击 OK** 保存 Kit

### 步骤 3：在项目中选择正确的 Kit

1. **Projects → Build Settings**
2. 在 **Kit** 下拉菜单中，选择刚创建的或已存在的 Windows Desktop Kit
3. 确保 **CMake Presets** 选择 **`windows-debug`**（如果支持）

### 步骤 4：修复并行构建设置

1. **Projects → Build Settings**
2. 找到 **Build Steps** 部分
3. 展开 **CMake** 构建步骤
4. 找到 **Parallel jobs** 或 **-j** 选项
5. **设置**：
   - 如果看到 **Parallel jobs** 输入框：
     - 设置为 `4` 或 `8`（根据您的 CPU 核心数）
     - 或留空（使用默认值）
   - 如果看到 **-j** 选项：
     - 确保值不是 `0`
     - 设置为正整数（如 `4`、`8`）或删除该选项

5. **或者使用环境变量**：
   - **Projects → Build Settings → Build Environment**
   - 添加环境变量：
     - **Name**: `CMAKE_BUILD_PARALLEL_LEVEL`
     - **Value**: `4`（或您的 CPU 核心数）

### 步骤 5：清理并重新配置

1. **清理构建目录**：
   - **Projects → Build Settings**
   - 点击 **Build Directory** 旁边的文件夹图标
   - 删除 `D:\Work\QGroundControl\output\QGC-Debug` 目录
   - 或使用菜单：**Build → Clean**

2. **重新配置 CMake**：
   - 点击 **Run CMake** 或 **Re-configure with Initial Parameters**

3. **验证配置**：
   - 在 **General Messages** 面板中，应该看到：
     - ✅ `-- Generator: Visual Studio 17 2022`
     - ✅ `Auto-detected Qt prefix: D:/Qt/6.10.1/mingw_64`
     - ✅ `-- Configuring done`
     - ❌ **不应该看到** Android 相关的内容

### 步骤 6：重新构建

1. 点击 **构建按钮**（锤子图标）或按 `Ctrl+B`
2. 构建命令应该是：
   ```
   cmake --build D:/Work/QGroundControl/output/QGC-Debug --target ALL_BUILD --config Debug --parallel
   ```
   或
   ```
   cmake --build D:/Work/QGroundControl/output/QGC-Debug --target ALL_BUILD --config Debug -j 4
   ```
   （注意：`-j` 后面应该是正整数，不是 `0`）

## 🎯 快速检查清单

配置完成后，检查：

- [ ] **Kit** 名称中**不包含** "Android"
- [ ] **Kit** 的 **Device** 是 `Desktop`
- [ ] **Kit** 的 **Compiler** 是 MSVC 2022 (x64)
- [ ] **CMake generator** 是 `Visual Studio 17 2022`
- [ ] **CMake Presets** 选择 `windows-debug`（如果支持）
- [ ] **并行构建参数** 不是 `-j 0`（应该是正整数或使用 `--parallel`）
- [ ] **构建目录** 是 `D:\Work\QGroundControl\output\QGC-Debug`

## ⚠️ 为什么不能使用 Android Kit？

Android Kit 是为 Android 平台构建的，需要：
- Android NDK
- Android SDK
- 不同的工具链和配置

而 QGroundControl 的 Windows 构建需要：
- Visual Studio 2022 编译器
- Windows Desktop 设备
- Visual Studio 17 2022 CMake 生成器

## 📝 验证构建命令

正确的构建命令应该是：

```powershell
cmake --build D:/Work/QGroundControl/output/QGC-Debug --target ALL_BUILD --config Debug --parallel
```

或

```powershell
cmake --build D:/Work/QGroundControl/output/QGC-Debug --target ALL_BUILD --config Debug -j 4
```

**不应该**是：
- ❌ `-j 0`（无效）
- ❌ 包含 Android 相关的参数

## 🚀 下一步

配置正确的 Kit 后：

1. **重新配置 CMake**（如果还没有）
2. **构建项目**：`Ctrl+B`
3. **运行项目**：`Ctrl+R`

可执行文件位置：`D:\Work\QGroundControl\output\QGC-Debug\Debug\QGroundControl.exe`
