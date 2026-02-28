# 修复 CMake 配置卡住问题

## 🔴 问题现象

打开工程后，**Configuring "QGroundControl"** 一直在转，没有进行任何操作。

## 🔍 原因分析

从检查结果看到：
1. **多个 CMake 进程在运行**（可能卡在依赖下载/构建）
2. **依赖构建目录正在更新**（subbuild 目录时间戳显示最近活动）
3. **可能正在下载或构建某些依赖**（如 SDL3、zlib、xz、zstd、libarchive 等）

## ✅ 解决方案

### 方案 1：取消并重新配置（推荐）

#### 步骤 1：停止 CMake 进程

1. **在 Qt Creator 中**：
   - 点击 **停止** 按钮（红色方块图标）
   - 或按 `Ctrl+C`

2. **或者在任务管理器中**：
   - 打开任务管理器（`Ctrl+Shift+Esc`）
   - 结束所有 `cmake.exe` 进程

#### 步骤 2：清理构建目录

**方法 A：使用 PowerShell**
```powershell
cd d:\Work\QGroundControl
Remove-Item -Recurse -Force "output\QGC-Debug" -ErrorAction SilentlyContinue
```

**方法 B：在文件管理器中**
- 删除 `D:\Work\QGroundControl\output\QGC-Debug` 目录

#### 步骤 3：确保所有依赖已下载

运行以下命令检查：
```powershell
cd d:\Work\QGroundControl
# 检查所有依赖
$deps = @{
    "ulog_cpp" = "external\ulog_cpp\CMakeLists.txt"
    "ArduPilotParams" = "external\ParameterRepository\Plane-4.0\apm.pdef.xml"
    "px4-gpsdrivers" = "external\PX4-GPSDrivers\src"
    "sdl_gamecontrollerdb" = "external\SDL_GameControllerDB\gamecontrollerdb.txt"
    "libevents" = "external\libevents\libs\cpp"
    "zlib" = "external\zlib\CMakeLists.txt"
    "xz" = "external\xz\CMakeLists.txt"
    "zstd" = "external\zstd\build\cmake"
    "libarchive" = "external\libarchive\CMakeLists.txt"
}

foreach ($d in $deps.GetEnumerator()) {
    if (Test-Path $d.Value) {
        Write-Host "[OK] $($d.Key)" -ForegroundColor Green
    } else {
        Write-Host "[缺失] $($d.Key)" -ForegroundColor Red
    }
}
```

#### 步骤 4：重新配置

1. **在 Qt Creator 中**：
   - **Projects → Build Settings**
   - 确认 **Build Directory** 为：`D:\Work\QGroundControl\output\QGC-Debug`
   - 点击 **Run CMake**

2. **或使用命令行**（更快）：
   ```powershell
   cd d:\Work\QGroundControl
   cmake -S . -B "output\QGC-Debug" `
       -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
       -DCMAKE_BUILD_TYPE=Debug `
       -G "Visual Studio 17 2022" `
       -A x64
   ```

### 方案 2：等待配置完成

如果配置正在进行中（下载依赖），可以等待：
- **SDL3** 下载和构建可能需要 **5-10 分钟**
- **zlib、xz、zstd、libarchive** 构建可能需要 **3-5 分钟**

**如何判断是否在正常工作**：
- 查看 **General Messages** 面板，应该看到下载/构建进度
- 检查 `output\QGC-Debug\_deps` 目录，文件应该持续更新

### 方案 3：使用命令行配置（更快）

如果 Qt Creator 一直卡住，使用命令行配置：

```powershell
cd d:\Work\QGroundControl

# 停止所有 CMake 进程
Get-Process -Name "cmake" -ErrorAction SilentlyContinue | Stop-Process -Force

# 清理构建目录
Remove-Item -Recurse -Force "output\QGC-Debug" -ErrorAction SilentlyContinue

# 重新配置
cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64

# 配置完成后，在 Qt Creator 中打开项目
```

## 🔧 如果仍然卡住

### 检查网络连接

某些依赖需要从 GitHub 下载，如果网络慢或需要代理：

1. **设置 Git 代理**（如果需要）：
   ```powershell
   git config --global http.proxy http://your-proxy:port
   ```

2. **或使用镜像**（如果可用）

### 检查磁盘空间

确保有足够的磁盘空间（至少 2-3 GB）

### 检查防病毒软件

某些防病毒软件可能会阻止 CMake 下载文件，临时禁用后重试

## 📝 预期时间

- **首次配置**：5-15 分钟（取决于网络和依赖下载）
- **后续配置**：1-3 分钟（如果依赖已缓存）

## ✅ 配置成功的标志

在 **General Messages** 面板中应该看到：
- ✅ `Configuring done`
- ✅ `Generating done`
- ✅ `Using local ulog_cpp from...`
- ✅ `Using local ArduPilotParams from...`
- ✅ 没有红色错误信息
