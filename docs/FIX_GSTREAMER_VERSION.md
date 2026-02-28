# 修复 GStreamer 版本检查问题

## ✅ 已修复

已修改 `cmake/find-modules/FindGStreamer.cmake`：
- **之前**：Windows 上使用严格版本匹配 `gstreamer-1.0=1.22.12`
- **现在**：改为 `>=` 匹配，允许更高版本（如 1.26.10）

## 🔧 环境变量设置

### 确认环境变量

环境变量 `GSTREAMER_1_0_ROOT_X86_64` 应该设置为：

```
d:\Dev\gstreamer\1.0\msvc_x86_64
```

### 设置方法

**方法 1：系统环境变量（推荐，永久生效）**

1. Win + R → 输入 `sysdm.cpl` → 回车
2. **高级** → **环境变量**
3. 在 **系统变量** 中找到或添加 `GSTREAMER_1_0_ROOT_X86_64`
4. 设置为：`d:\Dev\gstreamer\1.0\msvc_x86_64`
5. 点击 **确定** 保存
6. **重要**：关闭所有 PowerShell 窗口，重新打开一个新的

**方法 2：PowerShell 临时设置（仅当前会话）**

```powershell
$env:GSTREAMER_1_0_ROOT_X86_64 = "d:\Dev\gstreamer\1.0\msvc_x86_64"
```

### 验证路径

运行以下命令验证：

```powershell
$gst = "d:\Dev\gstreamer\1.0\msvc_x86_64"
Test-Path "$gst\lib"      # 应该返回 True
Test-Path "$gst\include" # 应该返回 True
Test-Path "$gst\bin"     # 应该返回 True
```

## 🚀 重新配置

设置好环境变量后，**重新打开一个新的 PowerShell 窗口**，然后运行：

```powershell
cd D:\Work\QGroundControl

cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64
```

## ✅ 预期结果

配置成功后应该看到：
- ✅ 没有 "Could not locate GStreamer" 错误
- ✅ 没有版本不匹配错误
- ✅ 看到 GStreamer 相关的配置信息
- ✅ CMake 配置继续执行

## 📝 版本说明

- **项目要求**：GStreamer >= 1.22.12（Windows）
- **您安装的**：GStreamer 1.26.10 ✅（符合要求）
- **版本检查**：已改为 `>=` 匹配，允许更高版本
