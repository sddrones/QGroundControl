# 永久修复 GStreamer 着色器构建问题

## 🔍 问题分析

### 根本原因

1. **依赖链问题**：`RGBA.frag.qsb.external` 依赖于 `RGBA.frag.qsb`，但 `qt_add_shaders` 生成的 `.qsb` 文件路径可能不确定
2. **构建顺序问题**：GLES 着色器生成命令可能在基础着色器生成之前执行
3. **路径引用问题**：硬编码的文件路径可能不匹配 `qt_add_shaders` 的实际输出路径

### 之前的临时修复

之前临时禁用了 GLES 着色器生成（`if(FALSE AND EXISTS ...)`），这虽然解决了构建错误，但不是永久解决方案。

## ✅ 永久修复方案

### 修复内容

修改了 `src/VideoManager/VideoReceiver/GStreamer/gstqml6gl/CMakeLists.txt`：

1. **使用目标依赖**：将 `add_custom_command` 的依赖从硬编码文件路径改为 `gstqml6gl_shaders` 目标
   - 这确保了基础着色器（包括 `RGBA.frag.qsb`）在 GLES 着色器生成之前完成构建

2. **添加目录创建**：使用 `CMAKE_COMMAND -E make_directory` 确保 `.qsb` 目录存在

3. **添加自定义目标**：创建 `gstqml6gl_gles_shader` 目标，确保 GLES 着色器被构建
   - 使用 `ALL` 关键字确保它在默认构建中包含

### 关键修改

```cmake
# 之前：依赖硬编码文件路径
DEPENDS
    ${RGBA_BASE_QSB}  # 可能不存在或路径不正确
    ${RGBA_GLES_SRC}

# 现在：依赖着色器目标
DEPENDS
    gstqml6gl_shaders  # 确保所有基础着色器先构建
    ${RGBA_GLES_SRC}
```

## 🔧 验证修复

### 1. 重新配置 CMake

在 Qt Creator 中：
- 点击 **Run CMake** 按钮
- 或使用菜单：**Build → Run CMake**

或使用命令行：
```powershell
cd D:\Work\QGroundControl
cmake -S . -B "output\QGC-Debug"
```

### 2. 重新构建

在 Qt Creator 中：
- 点击构建按钮（`Ctrl+B`）

或使用命令行：
```powershell
cmake --build output\QGC-Debug --config Debug
```

### 3. 验证着色器文件生成

检查以下文件是否生成：

```powershell
# 基础着色器（由 qt_add_shaders 生成）
Get-ChildItem "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb" -Filter "*.qsb"

# GLES 特定着色器（由 qsb-wrapper.py 生成）
Test-Path "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb\RGBA.frag.qsb.external"
```

应该看到：
- `RGBA.frag.qsb`（基础着色器）
- `RGBA.frag.qsb.external`（GLES 特定着色器）
- 其他基础着色器文件

## 📝 技术说明

### qt_add_shaders 工作原理

1. **配置阶段**：CMake 配置时，`qt_add_shaders` 创建自定义命令
2. **构建阶段**：执行 `qsb` 工具编译着色器，生成 `.qsb` 文件
3. **输出位置**：文件生成在 `${CMAKE_CURRENT_BINARY_DIR}/.qsb/` 目录下
4. **目标依赖**：通过 `OUTPUT_TARGETS` 参数创建目标（如 `gstqml6gl_shaders`）

### qsb-wrapper.py 工作原理

1. **复制基础文件**：从 `RGBA.frag.qsb` 复制到输出位置
2. **替换 GLES 变体**：使用 `qsb --replace` 将 GLES 特定着色器代码替换到 `.qsb` 文件的 `glsl,100es` 变体中
3. **生成最终文件**：输出 `RGBA.frag.qsb.external`

### 为什么这个修复有效？

1. **目标依赖确保顺序**：`gstqml6gl_shaders` 目标确保基础着色器先构建
2. **CMake 自动处理**：CMake 会自动解析目标依赖关系，确保正确的构建顺序
3. **路径一致性**：使用 `CMAKE_CURRENT_BINARY_DIR` 确保路径一致性

## ⚠️ 如果仍然失败

### 检查点 1：Qt ShaderTools 是否正确安装

```powershell
Test-Path "D:\Qt\6.10.1\mingw_64\bin\qsb.exe"
Test-Path "D:\Qt\6.10.1\mingw_64\lib\cmake\Qt6ShaderTools"
```

如果不存在，需要安装 Qt ShaderTools 模块。

### 检查点 2：查看构建日志

在 Qt Creator 的 **General Messages** 面板中查看：
- 是否有着色器编译错误
- `qsb` 工具是否被正确调用
- `qsb-wrapper.py` 是否成功执行

### 检查点 3：手动测试 qsb-wrapper.py

```powershell
$qsb = "D:\Qt\6.10.1\mingw_64\bin\qsb.exe"
$wrapper = "D:\Work\QGroundControl\output\QGC-Debug\cpm_modules\gstreamer_good_plugins\...\ext\qt6\qsb-wrapper.py"
$gles = "D:\Work\QGroundControl\output\QGC-Debug\cpm_modules\gstreamer_good_plugins\...\ext\qt6\RGBA_gles.frag"
$base = "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb\RGBA.frag.qsb"
$output = "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb\RGBA.frag.qsb.external"

python $wrapper $qsb $output $gles $base
```

## 🎯 预期结果

修复后：
- ✅ 基础着色器正常生成
- ✅ GLES 特定着色器正常生成
- ✅ 构建成功，无错误
- ✅ 视频功能正常工作（包括 Android/嵌入式平台）

## 📚 相关文件

- `src/VideoManager/VideoReceiver/GStreamer/gstqml6gl/CMakeLists.txt` - 主要修复文件
- `FIX_SHADER_BUILD_ERROR.md` - 之前的错误分析
- `SHADER_DISABLE_IMPACT.md` - 临时禁用方案的影响分析
