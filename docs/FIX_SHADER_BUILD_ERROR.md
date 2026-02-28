# 修复 GStreamer 着色器构建错误

## 🔴 错误信息

```
RCC: Error in '.../gstqml6gl_shaders1.qrc': Cannot find file '.../RGBA.frag.qsb.external'
```

## 🔍 问题分析

1. **着色器文件未生成**：`.qsb` 目录存在但是空的，说明 `qt_add_shaders` 没有成功生成着色器文件
2. **依赖链断裂**：`RGBA.frag.qsb.external` 依赖于 `RGBA.frag.qsb`，但基础着色器文件没有生成
3. **可能原因**：
   - Qt ShaderTools 模块未安装
   - qsb 工具未找到
   - 着色器编译过程失败

## ✅ 解决方案

### 方案 1：安装 Qt ShaderTools 模块（推荐）

Qt ShaderTools 是 Qt 6.10.1 的一个可选组件，需要单独安装：

1. **打开 Qt Maintenance Tool**
2. **选择"添加或移除组件"**
3. **展开 `Qt 6.10.1` → `MinGW 13.1.0 64-bit`**
4. **找到并勾选 `Qt ShaderTools`**
5. **点击"更新"安装**

### 方案 2：临时禁用 GLES 着色器（快速修复）

如果不需要 GLES 特定的着色器，可以临时修改 CMakeLists.txt：

编辑 `src/VideoManager/VideoReceiver/GStreamer/gstqml6gl/CMakeLists.txt`：

找到第 155 行：
```cmake
if(EXISTS "${QGC_GST_QT6_PLUGIN_PATH}/RGBA_gles.frag")
```

改为：
```cmake
if(FALSE AND EXISTS "${QGC_GST_QT6_PLUGIN_PATH}/RGBA_gles.frag")
```

这会禁用 GLES 着色器的生成，避免依赖错误。

### 方案 3：检查并修复着色器生成

1. **验证 Qt ShaderTools 是否安装**：
   ```powershell
   Test-Path "D:\Qt\6.10.1\mingw_64\bin\qsb.exe"
   Test-Path "D:\Qt\6.10.1\mingw_64\lib\cmake\Qt6ShaderTools"
   ```

2. **如果未安装，安装 Qt ShaderTools**（见方案 1）

3. **重新配置 CMake**：
   ```powershell
   cd D:\Work\QGroundControl
   cmake -S . -B "output\QGC-Debug"
   ```

4. **重新构建**：
   ```powershell
   cmake --build output\QGC-Debug --config Debug
   ```

## 🔧 验证修复

修复后，检查：

1. **qsb.exe 存在**：
   ```powershell
   Test-Path "D:\Qt\6.10.1\mingw_64\bin\qsb.exe"
   ```

2. **着色器文件生成**：
   ```powershell
   Get-ChildItem "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb" -Filter "*.qsb"
   ```

3. **构建成功**：不再出现 `Cannot find file 'RGBA.frag.qsb.external'` 错误

## 📝 说明

- Qt ShaderTools 用于将 GLSL 着色器编译为 Qt 的 `.qsb` 格式
- GStreamer QML6 GL 插件需要这些着色器文件来渲染视频
- 如果不需要视频功能，可以禁用 GStreamer 支持（设置 `QGC_ENABLE_GSTREAMER_VIDEO=OFF`）
