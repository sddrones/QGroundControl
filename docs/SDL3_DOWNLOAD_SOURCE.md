# SDL3 下载来源

## 📥 SDL3 下载位置

SDL3 会从 **GitHub** 下载：

**仓库地址**：`https://github.com/libsdl-org/SDL`

**具体配置**（在 `src/Joystick/CMakeLists.txt` 中）：
```cmake
CPMAddPackage(
    NAME SDL3
    VERSION 3.2.20
    GITHUB_REPOSITORY libsdl-org/SDL
    GIT_TAG release-3.2.20
    ...
)
```

## 🔍 下载详情

- **仓库**：`libsdl-org/SDL`
- **版本/标签**：`release-3.2.20`
- **下载方式**：通过 Git 克隆（使用 CPM）
- **目标目录**：`output\QGC-Debug\_deps\sdl3-src`

## ⏱️ 下载时间

- **首次下载**：5-15 分钟（取决于网络速度）
- **仓库大小**：约 50-100 MB
- **如果网络慢**：可能需要更长时间

## 🔧 如何检查下载进度

### 方法 1：检查源码目录

```powershell
cd d:\Work\QGroundControl
if (Test-Path "output\QGC-Debug\_deps\sdl3-src") {
    $size = (Get-ChildItem "output\QGC-Debug\_deps\sdl3-src" -Recurse -ErrorAction SilentlyContinue | 
        Measure-Object -Property Length -Sum).Sum
    Write-Host "SDL3 已下载: $([math]::Round($size/1MB, 2)) MB"
} else {
    Write-Host "SDL3 正在下载中..."
}
```

### 方法 2：检查网络活动

- 打开任务管理器
- 查看网络使用情况
- 如果有下载活动，说明正在下载 SDL3

### 方法 3：检查 Git 进程

```powershell
Get-Process -Name "git" -ErrorAction SilentlyContinue
```

如果有 Git 进程在运行，说明正在克隆仓库。

## 🚀 加速下载（可选）

### 方案 1：使用镜像（如果可用）

如果 GitHub 访问慢，可以：
1. 使用代理
2. 使用 GitHub 镜像站点

### 方案 2：手动下载（高级）

如果需要，可以手动下载 SDL3 到 `external/SDL` 目录，然后修改 `src/Joystick/CMakeLists.txt` 使用本地路径（类似其他依赖）。

**手动下载步骤**：
1. 访问：https://github.com/libsdl-org/SDL/releases/tag/release-3.2.20
2. 下载 ZIP 文件
3. 解压到 `external/SDL`
4. 修改 `src/Joystick/CMakeLists.txt` 添加本地路径检查

## ✅ 下载完成后

下载完成后，CMake 会继续：
1. 配置 SDL3（1-2 分钟）
2. 处理其他依赖
3. 完成配置

## 📝 总结

- **来源**：GitHub (`libsdl-org/SDL`)
- **版本**：`release-3.2.20`
- **方式**：Git 克隆（通过 CPM）
- **时间**：5-15 分钟（首次）
- **位置**：`output\QGC-Debug\_deps\sdl3-src`

**请耐心等待 SDL3 下载完成！**
