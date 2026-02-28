# 修复 Qt 工具链文件错误

## 🔴 错误信息

```
D:\Work\QGroundControl\CMakeLists.txt:88: error: Could not find toolchain file: /lib/cmake/Qt6/qt.toolchain.cmake
```

## ✅ 解决方案

### 原因
CMake 在调用 `project()` 时查找 Qt 工具链文件，但 `CMAKE_PREFIX_PATH` 未在 `project()` 之前正确设置。

### 已修复
已在 `CMakeLists.txt` 中添加自动检测逻辑，在 `project()` 调用之前设置 `CMAKE_PREFIX_PATH`。

### 在 Qt Creator 中配置

**重要**：确保在 Qt Creator 中正确设置 `CMAKE_PREFIX_PATH`：

1. **Projects → Build Settings**
2. **CMake Variables** 部分
3. 找到或添加 `CMAKE_PREFIX_PATH`
4. 设置为：`D:/Qt/6.10.1/mingw_64`

### 方法 1：使用 CMake Variables

1. 在 **CMake Variables** 表格中
2. 找到 `CMAKE_PREFIX_PATH` 行
3. 点击值列，输入：`D:/Qt/6.10.1/mingw_64`
4. 如果不存在，点击 **Add** 添加：
   - **Name**: `CMAKE_PREFIX_PATH`
   - **Value**: `D:/Qt/6.10.1/mingw_64`

### 方法 2：使用 Initial Configuration

1. 在 **CMake** 部分
2. 点击 **Change** 按钮（在 Configuration 旁边）
3. 在 **Initial Configuration** 中添加：
   ```
   CMAKE_PREFIX_PATH=D:/Qt/6.10.1/mingw_64
   ```

### 方法 3：使用 CMake Presets（推荐）

1. 在 **Build Settings** 页面
2. 找到 **CMake Presets** 下拉菜单
3. 选择 **windows-debug** preset（已配置 `CMAKE_PREFIX_PATH`）

### 清理并重新配置

1. **删除旧的构建目录**（如果存在）：
   - `D:\Work\build\QGC-Debug`（旧路径）
   - 或 `D:\Work\QGroundControl\output\QGC-Debug`（新路径）

2. **设置正确的构建目录**：
   - `D:\Work\QGroundControl\output\QGC-Debug`

3. **运行 CMake**：
   - 点击 **Run CMake** 或 **Re-configure with Initial Parameters**

## ✅ 验证

配置成功后应该看到：
- ✅ 没有 "Could not find toolchain file" 错误
- ✅ CMake 配置正常进行
- ✅ 所有依赖正确找到

## 📝 技术说明

修复内容：
- 在 `CMakeLists.txt` 的 `project()` 调用之前添加了 `CMAKE_PREFIX_PATH` 自动检测
- 如果 `CMAKE_PREFIX_PATH` 未设置，会尝试从常见安装路径自动检测
- 优先使用用户通过 CMake 变量或预设提供的路径
