# CMAKE_PREFIX_PATH 配置说明

## ✅ 您的配置是正确的

从截图可以看到：
- ✅ `CMAKE_PREFIX_PATH` 已设置
- ✅ 值为 `%{Qt:QT_INSTALL_PREFIX}`（Qt Creator 变量）
- ✅ 已正确解析为 `D:/Qt/6.10.1/mingw_64`（从 CMakeCache.txt 确认）

## 🔴 当前问题

虽然 `CMAKE_PREFIX_PATH` 设置正确，但配置仍然失败：
```
CMake project configuration failed. No CMake configuration for build type "Debug" found.
```

## 🔧 解决方案

### 步骤 1：查看详细错误信息

1. 在 Qt Creator 底部，切换到 **General Messages** 面板
2. 查看 CMake 配置的详细输出
3. 找到具体的错误信息（可能是依赖下载失败或其他问题）

### 步骤 2：清理并重新配置

1. **删除构建目录**：
   - 在文件管理器中删除：`D:\Work\QGroundControl\output\QGC-Debug`
   - 或者在 Qt Creator 中：**Projects → Build Settings → 点击 Build Directory 旁边的文件夹图标 → 删除目录**

2. **重新运行 CMake**：
   - 点击 **Run CMake** 按钮
   - 或者点击 **Re-configure with Initial Parameters**

### 步骤 3：如果仍有问题

可以尝试将 `CMAKE_PREFIX_PATH` 改为直接路径（而不是变量）：

1. 在 **CMake Variables** 表格中
2. 找到 `CMAKE_PREFIX_PATH` 行
3. 点击值列，将 `%{Qt:QT_INSTALL_PREFIX}` 改为：`D:/Qt/6.10.1/mingw_64`
4. 点击 **Run CMake**

## 📝 说明

`%{Qt:QT_INSTALL_PREFIX}` 是 Qt Creator 的内部变量，通常会自动解析为当前 Kit 使用的 Qt 安装路径。如果解析正确（已确认），则不需要改为直接路径。

当前配置失败更可能是其他原因（如依赖下载、CMake 版本等），请查看 **General Messages** 面板获取详细错误信息。
