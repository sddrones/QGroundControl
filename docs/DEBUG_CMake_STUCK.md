# 调试 CMake 配置卡住问题

## 🔴 当前状态

配置卡在 `Using local sdl_gamecontrollerdb from D:\Work\QGroundControl\external\SDL_GameControllerDB` 这一行。

## 🔍 可能的原因

1. **SDL3 下载/构建**：`sdl_gamecontrollerdb` 之后是 SDL3 库的下载和构建，这是一个大依赖
2. **qt_add_resources 处理大文件**：处理 574 KB 的文本文件可能需要一些时间
3. **CMake 内部操作**：CMake 可能在执行某些内部操作

## ✅ 调试步骤

### 步骤 1：检查 CMake 进程

```powershell
Get-Process -Name "cmake" | Select-Object Id, CPU, StartTime
```

如果 CPU 使用率很高，说明正在工作（可能是下载/构建 SDL3）

### 步骤 2：检查 SDL3 下载状态

```powershell
cd d:\Work\QGroundControl
if (Test-Path "output\QGC-Debug\_deps\sdl3-subbuild") {
    Write-Host "SDL3 正在下载/构建"
    Get-ChildItem "output\QGC-Debug\_deps\sdl3-subbuild" -Recurse | 
        Where-Object { $_.LastWriteTime -gt (Get-Date).AddMinutes(-5) } | 
        Select-Object FullName, LastWriteTime | 
        Select-Object -First 5
}
```

### 步骤 3：查看详细日志

在另一个终端运行：
```powershell
cd d:\Work\QGroundControl
Get-Content "output\QGC-Debug\CMakeFiles\CMakeOutput.log" -Wait -Tail 20
```

### 步骤 4：检查网络活动

如果 SDL3 正在从 GitHub 下载，可能需要等待：
- SDL3 仓库很大（几十 MB）
- 如果网络慢，可能需要 5-10 分钟

## 🚀 解决方案

### 方案 1：等待完成

如果 CMake 进程的 CPU 使用率 > 0，说明正在工作，可以等待：
- SDL3 下载：5-10 分钟（取决于网络）
- SDL3 构建：10-20 分钟（首次构建）

### 方案 2：使用详细输出

重新运行配置，使用详细输出：
```powershell
cd d:\Work\QGroundControl
cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64 `
    --debug-output
```

### 方案 3：检查是否有错误

查看 CMakeError.log：
```powershell
cd d:\Work\QGroundControl
if (Test-Path "output\QGC-Debug\CMakeFiles\CMakeError.log") {
    Get-Content "output\QGC-Debug\CMakeFiles\CMakeError.log" -Tail 50
}
```

## 📝 预期时间

- **sdl_gamecontrollerdb**：< 1 秒（已修复，直接使用本地路径）
- **SDL3 下载**：5-10 分钟（首次，取决于网络）
- **SDL3 配置**：1-2 分钟
- **其他依赖**：1-2 分钟（已在 external 目录中）

**总配置时间**：首次可能需要 10-20 分钟（主要是 SDL3）

## ✅ 验证配置成功

配置完成后应该看到：
```
-- Configuring done
-- Generating done
```
