# 手动下载依赖指南

由于 Git 克隆出现问题（"multiple updates for ref" 错误），您可以手动下载依赖。

## ✅ ulog_cpp - 已解决

ulog_cpp 已经成功下载到 `external\ulog_cpp` 目录。

## ⚠️ ArduPilotParams - 需要手动下载

### 方法 1：使用浏览器下载（推荐）

1. **访问 GitHub**：
   - 打开：https://github.com/ArduPilot/ParameterRepository
   
2. **下载 ZIP**：
   - 点击绿色的 **"Code"** 按钮
   - 选择 **"Download ZIP"**
   - 保存 ZIP 文件

3. **解压到正确位置**：
   - 解压 ZIP 文件
   - 将解压后的文件夹重命名为 `ParameterRepository`
   - 移动到：`d:\Work\QGroundControl\external\ParameterRepository`
   - **重要**：确保目录结构是 `external\ParameterRepository\Plane-4.0\apm.pdef.xml`

4. **验证**：
   ```powershell
   Test-Path "d:\Work\QGroundControl\external\ParameterRepository\Plane-4.0\apm.pdef.xml"
   ```
   应该返回 `True`

### 方法 2：使用 PowerShell 下载（如果网络允许）

```powershell
cd d:\Work\QGroundControl
New-Item -ItemType Directory -Force -Path "external\ParameterRepository" | Out-Null

# 下载 ZIP
$url = "https://github.com/ArduPilot/ParameterRepository/archive/refs/heads/main.zip"
$zipFile = "external\ParameterRepository.zip"
Invoke-WebRequest -Uri $url -OutFile $zipFile

# 解压
Expand-Archive -Path $zipFile -DestinationPath "external" -Force

# 重命名并移动
Move-Item "external\ParameterRepository-main" "external\ParameterRepository" -Force

# 清理
Remove-Item $zipFile

# 验证
Test-Path "external\ParameterRepository\Plane-4.0\apm.pdef.xml"
```

### 方法 3：使用 Git 客户端（如 GitHub Desktop）

1. 安装 GitHub Desktop 或其他 Git 客户端
2. 克隆仓库：`https://github.com/ArduPilot/ParameterRepository.git`
3. 复制到 `external\ParameterRepository`

## 🔧 修复 Git 配置（可选）

如果 Git 问题持续存在，可以尝试：

```powershell
# 清理 Git 配置
git config --global --unset core.preloadindex
git config --global --unset core.fscache
git config --global --unset gc.auto

# 重置 Git 缓存
git config --global http.postBuffer 524288000
git config --global http.sslVerify true

# 如果使用代理
# git config --global http.proxy http://your-proxy:port
```

## ✅ 验证所有依赖

运行以下命令验证：

```powershell
cd d:\Work\QGroundControl

# 检查 ulog_cpp
if (Test-Path "external\ulog_cpp\CMakeLists.txt") {
    Write-Host "ulog_cpp: OK" -ForegroundColor Green
} else {
    Write-Host "ulog_cpp: MISSING" -ForegroundColor Red
}

# 检查 ArduPilotParams
if (Test-Path "external\ParameterRepository\Plane-4.0\apm.pdef.xml") {
    Write-Host "ArduPilotParams: OK" -ForegroundColor Green
} else {
    Write-Host "ArduPilotParams: MISSING" -ForegroundColor Red
}
```

## 🚀 配置项目

依赖下载完成后：

1. **在 Qt Creator 中**：
   - 清理构建目录
   - 重新运行 CMake 配置

2. **或使用命令行**：
   ```powershell
   cd d:\Work\QGroundControl
   Remove-Item -Recurse -Force "D:\Work\build\QGC-Debug" -ErrorAction SilentlyContinue
   cmake -S . -B "D:\Work\build\QGC-Debug" `
       -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
       -DCMAKE_BUILD_TYPE=Debug `
       -G "Visual Studio 17 2022" `
       -A x64
   ```

## 📝 当前状态

- ✅ **ulog_cpp**: 已下载到 `external\ulog_cpp`
- ⚠️ **ArduPilotParams**: 需要手动下载到 `external\ParameterRepository`

## 💡 提示

- 如果手动下载后仍然失败，检查目录结构是否正确
- 确保 `external\ParameterRepository\Plane-4.0\apm.pdef.xml` 文件存在
- CMakeLists.txt 已经修改为优先使用本地路径
