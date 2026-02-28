# GStreamer 配置指南

## ✅ 当前状态

- ✅ Runtime 已安装到：`d:\Dev\gstreamer\`
- ✅ 环境变量 `GSTREAMER_1_0_ROOT_X86_64` 已设置
- ⏳ Development installer 正在下载

## 🔧 重要：环境变量路径设置

GStreamer 安装后，**环境变量应该指向包含 `lib`、`include`、`bin` 的完整路径**。

### 标准路径结构

GStreamer 安装后通常会有以下结构：

```
d:\Dev\gstreamer\
  └── 1.0\
      └── msvc_x86_64\
          ├── bin\
          ├── lib\
          ├── include\
          └── ...
```

### 环境变量设置

**环境变量 `GSTREAMER_1_0_ROOT_X86_64` 应该设置为：**

```
d:\Dev\gstreamer\1.0\msvc_x86_64
```

**不是** `d:\Dev\gstreamer\`（根目录）

## 📝 安装 Development Installer 后的步骤

### 步骤 1：确认安装路径

安装完 development installer 后，检查：

```powershell
cd d:\Dev\gstreamer
Get-ChildItem -Recurse -Directory -Depth 2 | Where-Object { $_.Name -eq "lib" -or $_.Name -eq "include" } | Select-Object FullName
```

应该看到类似：
- `d:\Dev\gstreamer\1.0\msvc_x86_64\lib`
- `d:\Dev\gstreamer\1.0\msvc_x86_64\include`

### 步骤 2：设置环境变量

**如果路径是 `d:\Dev\gstreamer\1.0\msvc_x86_64`：**

1. 打开 **系统环境变量设置**（Win + R → `sysdm.cpl` → 高级 → 环境变量）
2. 编辑 `GSTREAMER_1_0_ROOT_X86_64`
3. 设置为：`d:\Dev\gstreamer\1.0\msvc_x86_64`
4. 点击 **确定** 保存

**或者直接在 PowerShell 中临时设置（仅当前会话）：**

```powershell
$env:GSTREAMER_1_0_ROOT_X86_64 = "d:\Dev\gstreamer\1.0\msvc_x86_64"
```

### 步骤 3：验证路径

```powershell
$gst = $env:GSTREAMER_1_0_ROOT_X86_64
if (Test-Path "$gst\lib") { Write-Host "lib 目录存在" -ForegroundColor Green }
if (Test-Path "$gst\include") { Write-Host "include 目录存在" -ForegroundColor Green }
if (Test-Path "$gst\bin") { Write-Host "bin 目录存在" -ForegroundColor Green }
```

### 步骤 4：重新运行 CMake

**重要**：设置环境变量后，**必须重新打开一个新的 PowerShell 窗口**，然后运行：

```powershell
cd D:\Work\QGroundControl

cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64
```

## ✅ 验证成功

配置成功后应该看到：
- ✅ 没有 "Could not locate GStreamer" 错误
- ✅ 看到 GStreamer 相关的配置信息
- ✅ CMake 配置继续执行

## 📝 如果路径不同

如果您的 GStreamer 安装路径结构不同，请告诉我实际的路径结构，我可以帮您调整环境变量设置。
