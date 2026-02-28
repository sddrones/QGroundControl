# 修复 Ninja Generator 问题

## 🔴 当前问题（从截图看到）

1. ✅ **Kit 选择正确**：`Desktop Qt 6.10.1 MinGW 64-bit`（这是正确的 Windows Desktop Kit）
2. ❌ **CMake Generator 错误**：`CMAKE_GENERATOR`: `Ninja`（应该改为 `Visual Studio 17 2022`）
3. ⚠️ **CMAKE_PREFIX_PATH 使用占位符**：`%{Qt:QT_INSTALL_PREFIX}`（应该明确设置为 `D:/Qt/6.10.1/mingw_64`）
4. ⚠️ **构建目录**：`D:\Work\QGroundControl\build\Desktop_Qt_6_10_1_MinGW_64_bit-Debug`（与之前配置的不同）
5. ❌ **错误信息**：
   - `CMake project configuration failed. No CMake configuration for build type "Debug" found.`
   - `ninja: build stopped: subcommand failed.`

## ✅ 解决方案

### 方法 1：使用 CMake Preset（最简单，推荐）

这是最简单的方法，会自动设置所有正确的参数：

1. **Projects → Build Settings**
2. 在右侧 CMake 配置区域，找到 **CMake Presets** 下拉菜单
3. 选择 **`windows-debug`**
4. 这会自动设置：
   - ✅ `CMAKE_GENERATOR` = `Visual Studio 17 2022`
   - ✅ `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
   - ✅ `CMAKE_BUILD_TYPE` = `Debug`
   - ✅ `binaryDir` = `output/QGC-Debug`
5. 点击 **Run CMake** 重新配置

### 方法 2：手动修改 CMake Variables

如果方法 1 不可用，手动修改：

1. **Projects → Build Settings**
2. 在 **CMake Variables** 表格中：

   **修改现有变量**：
   - 找到 `CMAKE_GENERATOR`，将值从 `Ninja` 改为 `Visual Studio 17 2022`
   - 找到 `CMAKE_PREFIX_PATH`，将值从 `%{Qt:QT_INSTALL_PREFIX}` 改为 `D:/Qt/6.10.1/mingw_64`

   **或添加新变量**（如果不存在）：
   - 点击 **Add** 按钮
   - **Name**: `CMAKE_GENERATOR`，**Value**: `Visual Studio 17 2022`
   - **Name**: `CMAKE_GENERATOR_PLATFORM`，**Value**: `x64`
   - **Name**: `CMAKE_PREFIX_PATH`，**Value**: `D:/Qt/6.10.1/mingw_64`

3. **修改构建目录**（可选，推荐）：
   - 点击 **Build Directory** 旁边的文件夹图标
   - 将路径改为：`D:\Work\QGroundControl\output\QGC-Debug`
   - 或点击 **Change** 按钮，手动输入路径

4. 点击 **Run CMake** 重新配置

### 方法 3：使用 Initial Configuration

1. **Projects → Build Settings**
2. 在 **CMake** 部分，找到 **Configuration**
3. 点击 **Change** 按钮
4. 在 **Initial Configuration** 文本框中，**清空**所有内容
5. 添加以下内容：
   ```
   -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -DCMAKE_BUILD_TYPE=Debug
   ```
6. 点击 **OK**
7. 点击 **Run CMake** 重新配置

### 方法 4：在 Kit 级别配置（永久解决）

这样可以永久修复这个 Kit 的配置：

1. **Tools → Options → Kits**
2. 选择 **`Desktop Qt 6.10.1 MinGW 64-bit`** Kit
3. 点击 **CMake** 部分
4. **CMake generator**：
   - 点击 **Change...** 按钮
   - 选择或输入：`Visual Studio 17 2022`
   - 点击 **OK**
5. **CMake Configuration**：
   - 点击 **Change...** 按钮
   - 如果支持 **CMake Presets**，选择 **`windows-debug`**
   - 或手动配置（见方法 3）
6. 点击 **OK** 保存 Kit 配置
7. 回到项目，点击 **Run CMake** 重新配置

## 🔧 详细操作步骤（针对您的截图）

根据您的截图，具体操作：

### 步骤 1：修改 CMake Generator

1. 在 **Projects → Build Settings** 页面
2. 在右侧 **CMake Variables** 表格中
3. 找到 `CMAKE_GENERATOR` 这一行
4. 双击 **Value** 列，将 `Ninja` 改为 `Visual Studio 17 2022`
5. 按 `Enter` 确认

### 步骤 2：修改 CMAKE_PREFIX_PATH

1. 在同一表格中
2. 找到 `CMAKE_PREFIX_PATH` 这一行
3. 双击 **Value** 列，将 `%{Qt:QT_INSTALL_PREFIX}` 改为 `D:/Qt/6.10.1/mingw_64`
4. 按 `Enter` 确认

### 步骤 3：修改构建目录（可选）

1. 在 **Build Directory** 部分
2. 点击文件夹图标或 **Change** 按钮
3. 将路径改为：`D:\Work\QGroundControl\output\QGC-Debug`
4. 点击 **OK**

### 步骤 4：清理并重新配置

1. **删除旧的构建目录**（如果存在）：
   - 在文件管理器中删除：`D:\Work\QGroundControl\build\Desktop_Qt_6_10_1_MinGW_64_bit-Debug`
   - 或使用菜单：**Build → Clean**

2. **重新配置 CMake**：
   - 点击 **Run CMake** 按钮
   - 或使用菜单：**Build → Run CMake**

3. **验证配置**：
   - 在 **General Messages** 面板中，应该看到：
     - ✅ `-- Generator: Visual Studio 17 2022`
     - ✅ `Auto-detected Qt prefix: D:/Qt/6.10.1/mingw_64`
     - ✅ `-- Configuring done`
     - ✅ `-- Generating done`
     - ❌ **不应该看到**：
       - `ninja` 相关错误
       - `Could not find toolchain file` 错误

## 🎯 推荐操作顺序

1. **首先尝试方法 1**（使用 CMake Preset）- 最简单
2. 如果方法 1 不可用，使用 **方法 2**（手动修改 CMake Variables）
3. 如果问题仍然存在，使用 **方法 4**（在 Kit 级别配置）- 永久解决

## ⚠️ 为什么不能使用 Ninja？

虽然 Ninja 是一个快速的构建系统，但：
- 您的系统可能没有安装 Ninja
- Visual Studio 生成器更适合 Windows 开发环境
- 项目已经配置为使用 Visual Studio 17 2022 生成器

## 📝 验证配置成功

配置完成后，检查：

- [ ] `CMAKE_GENERATOR` = `Visual Studio 17 2022`（不是 `Ninja`）
- [ ] `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`（不是占位符）
- [ ] **General Messages** 中显示 `-- Generator: Visual Studio 17 2022`
- [ ] **General Messages** 中显示 `-- Configuring done`
- [ ] **General Messages** 中显示 `-- Generating done`
- [ ] 没有 `ninja` 相关错误
- [ ] 可以点击构建按钮（锤子图标）

## 🚀 下一步

配置成功后：

1. **构建项目**：点击构建按钮（`Ctrl+B`）
2. **运行项目**：点击运行按钮（`Ctrl+R`）

可执行文件位置：`D:\Work\QGroundControl\output\QGC-Debug\Debug\QGroundControl.exe`
