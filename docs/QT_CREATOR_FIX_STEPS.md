# Qt Creator 配置修复步骤（详细）

## 🔴 当前问题

从错误日志看到：
1. `CMAKE_PREFIX_PATH` 被设置为空字符串
2. `CMAKE_TOOLCHAIN_FILE` 被设置为错误的相对路径 `/lib/cmake/Qt6/qt.toolchain.cmake`
3. 使用了 Ninja 生成器但未找到
4. 残留了 Android 配置变量

## ✅ 修复步骤

### 步骤 1：清理 CMake Variables

1. **Projects → Build Settings**
2. 在 **CMake Variables** 表格中，**删除**以下变量（如果存在）：
   - ❌ `CMAKE_TOOLCHAIN_FILE`
   - ❌ `ANDROID_ABI`
   - ❌ `ANDROID_PLATFORM`
   - ❌ `ANDROID_NDK`
   - ❌ `CMAKE_GENERATOR`（如果设置为 Ninja）

3. **修改** `CMAKE_PREFIX_PATH`：
   - 如果值是 `%{Qt:QT_INSTALL_PREFIX}`，改为：`D:/Qt/6.10.1/mingw_64`
   - 如果值是空的，设置为：`D:/Qt/6.10.1/mingw_64`

### 步骤 2：设置生成器

**方法 A：使用 Initial Configuration**

1. 在 **CMake** 部分
2. 点击 **Change** 按钮
3. 在 **Initial Configuration** 中，**清空**所有内容
4. 添加：
   ```
   -G "Visual Studio 17 2022" -A x64
   ```

**方法 B：使用 CMake Variables**

在 **CMake Variables** 表格中添加：
- **Name**: `CMAKE_GENERATOR`
- **Value**: `Visual Studio 17 2022`

### 步骤 3：清理构建目录

1. 关闭 Qt Creator
2. 在文件管理器中删除：`D:\Work\QGroundControl\output\QGC-Debug`
3. 重新打开 Qt Creator

### 步骤 4：重新配置

1. **Projects → Build Settings**
2. 确认 **Build Directory** 为：`D:\Work\QGroundControl\output\QGC-Debug`
3. 点击 **Run CMake**

### 步骤 5：验证配置

在 **General Messages** 面板中，应该看到：
- ✅ `Auto-detected Qt prefix: D:/Qt/6.10.1/mingw_64`
- ✅ `Using local ulog_cpp from...`
- ✅ `Using local ArduPilotParams from...`
- ✅ 没有 "Could not find toolchain file" 错误
- ✅ 没有 "Ninja" 相关错误

## 🎯 推荐方法：使用 CMake Presets

最简单的方法是使用我们已配置的 CMake Presets：

1. **Projects → Build Settings**
2. 找到 **CMake Presets** 下拉菜单
3. 选择 **windows-debug**
4. 这会自动设置所有正确的参数，包括：
   - `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
   - `CMAKE_BUILD_TYPE` = `Debug`
   - `CMAKE_GENERATOR` = `Visual Studio 17 2022`

## ⚠️ 如果仍然失败

如果配置仍然失败，请：

1. **查看 General Messages 面板**的完整输出
2. **复制错误信息**发给我
3. 检查是否还有其他依赖需要下载

## 📝 技术说明

Qt Creator 可能从之前的 Android Kit 配置中保留了错误的变量。这些变量会干扰 Windows Desktop 构建。手动清理这些变量后，配置应该能成功。
