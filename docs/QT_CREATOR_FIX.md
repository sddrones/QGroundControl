# Qt Creator CMake 配置错误解决方案

## 🔴 问题分析

从您的截图看到：
1. **错误**：CMake project configuration failed. No CMake configuration for build type "Debug" found.
2. **问题**：当前选择了 **Android Kit**（从 `ANDROID_ABI: arm64-v8a` 可以看出）
3. **原因**：您需要构建 Windows 桌面版本，而不是 Android 版本

## ✅ 解决方案

### 方案 1：切换到 Windows Desktop Kit（推荐）

#### 步骤 1：选择正确的 Kit

1. 在 Qt Creator 左侧，点击 **Projects**（项目）图标
2. 在 **Build Settings** 页面顶部，找到 **Kit** 选择下拉菜单
3. **取消选择 Android Kit**
4. **选择 Windows Desktop Kit**，例如：
   - "Desktop Qt 6.10.1 MinGW 64-bit" 
   - 或 "Desktop Qt 6.10.1 MSVC2022 64-bit"（如果已安装）

#### 步骤 2：配置 CMake 变量

在 **Build Settings** 页面的 **CMake** 部分：

1. 找到 **CMake Variables** 表格
2. 找到 `CMAKE_PREFIX_PATH` 这一行
3. 点击值列，将 `%{Qt:QT_INSTALL_PREFIX}` 改为：
   ```
   D:/Qt/6.10.1/mingw_64
   ```
   或者直接输入完整路径。

4. 如果 `CMAKE_PREFIX_PATH` 不在列表中，点击 **Add** 按钮添加：
   - **Name**: `CMAKE_PREFIX_PATH`
   - **Value**: `D:/Qt/6.10.1/mingw_64`

#### 步骤 3：清理并重新配置

1. 点击 **Re-configure with Initial Parameters** 按钮
2. 或者删除构建目录：
   - 在 **Build Directory** 中显示的路径（如 `D:\Work\build\Android-debug`）
   - 手动删除该目录
   - 然后点击 **Run CMake** 或 **Configure Project**

#### 步骤 4：验证配置

配置成功后，您应该看到：
- ✅ 没有错误信息
- ✅ CMake Variables 中所有 Qt6 组件都正确找到
- ✅ 构建目录应该是类似 `D:\Work\build\Desktop_Qt_6_10_1_MinGW_64_bit-Debug` 的路径

### 方案 2：手动设置构建目录和 CMake 参数

如果方案 1 不行，可以手动配置：

1. 在 **Build Settings** 页面：
   - **Build Directory**: 改为 `D:\Work\build\QGC-Debug`（或任何您喜欢的路径）

2. 在 **CMake** 部分：
   - 点击 **Change** 按钮（在 Configuration 旁边）
   - 在 **Initial Configuration** 中添加：
     ```
     CMAKE_PREFIX_PATH=D:/Qt/6.10.1/mingw_64
     CMAKE_BUILD_TYPE=Debug
     ```

3. 点击 **Run CMake** 按钮

### 方案 3：使用 CMake Presets（如果支持）

如果您的 Qt Creator 支持 CMake Presets：

1. 在 **Build Settings** 页面
2. 找到 **CMake Presets** 选项
3. 选择 **windows-mingw** preset（我们在 CMakePresets.json 中创建的）

## 🔧 详细操作步骤

### 1. 切换 Kit

```
Projects → Build Settings → Kit 下拉菜单
选择：Desktop Qt 6.10.1 MinGW 64-bit
```

### 2. 设置 CMAKE_PREFIX_PATH

```
Projects → Build Settings → CMake → CMake Variables
找到 CMAKE_PREFIX_PATH，设置为：D:/Qt/6.10.1/mingw_64
```

### 3. 清理构建目录

```
删除：D:\Work\build\Android-debug
或改为新的构建目录：D:\Work\build\QGC-Debug
```

### 4. 重新配置

```
点击 "Run CMake" 或 "Re-configure with Initial Parameters"
```

## ⚠️ 常见问题

### Q1: 找不到 Windows Desktop Kit？

**解决**：
1. Tools → Options → Kits
2. 检查是否有 Desktop Kit
3. 如果没有，需要配置：
   - **Qt Versions**: 添加 `D:\Qt\6.10.1\mingw_64\bin\qmake.exe`
   - **Kits**: 创建新 Kit，选择刚添加的 Qt 版本

### Q2: CMAKE_PREFIX_PATH 设置后仍然找不到 Qt？

**解决**：
1. 确认路径正确：`D:/Qt/6.10.1/mingw_64`（使用正斜杠）
2. 检查 Qt 安装是否完整
3. 查看 **General Messages** 输出面板，查看详细错误信息

### Q3: 配置后仍然失败？

**解决**：
1. 查看 **General Messages** 输出面板的详细错误
2. 确认所有必需的 Qt 组件已安装
3. 尝试使用命令行先配置：
   ```powershell
   cmake -S . -B build-test -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" -G "MinGW Makefiles"
   ```

## 📝 验证成功标志

配置成功后，您应该看到：
- ✅ 没有红色错误信息
- ✅ CMake Variables 中显示所有 Qt6 组件路径
- ✅ 可以点击构建按钮（锤子图标）
- ✅ 构建目录包含 CMakeCache.txt 文件

## 🎯 快速检查清单

- [ ] 选择了 Windows Desktop Kit（不是 Android）
- [ ] CMAKE_PREFIX_PATH 设置为 `D:/Qt/6.10.1/mingw_64`
- [ ] 构建目录不包含 "Android"
- [ ] 点击了 "Run CMake" 或重新配置
- [ ] 查看 General Messages 确认没有错误
