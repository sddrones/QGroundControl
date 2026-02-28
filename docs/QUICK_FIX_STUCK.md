# 快速修复：CMake 配置卡住

## 🔴 当前状态

- **5 个 CMake 进程正在运行**
- CMake 正在尝试下载/构建依赖
- 配置过程卡住，没有进展

## ✅ 立即操作（3步）

### 步骤 1：停止 CMake 进程

**在 Qt Creator 中**：
1. 点击 **停止** 按钮（红色方块图标）
2. 或按 `Ctrl+C`

**或使用 PowerShell**：
```powershell
Get-Process -Name "cmake" | Stop-Process -Force
```

### 步骤 2：清理构建目录

```powershell
cd d:\Work\QGroundControl
Remove-Item -Recurse -Force "output\QGC-Debug" -ErrorAction SilentlyContinue
```

### 步骤 3：使用命令行重新配置（更快）

```powershell
cd d:\Work\QGroundControl

# 重新配置（使用本地依赖）
cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64
```

**配置时间**：应该只需要 **1-2 分钟**（因为依赖已在 `external` 目录中）

## 🔍 为什么卡住？

CMake 可能正在：
1. **从 GitHub 下载依赖**（虽然已在 `external` 目录中）
2. **构建依赖**（使用 Visual Studio 生成器构建可能需要很长时间）
3. **等待网络响应**（如果网络慢或需要代理）

## ✅ 配置成功后

在 Qt Creator 中：
1. **Projects → Build Settings**
2. **Build Directory** 设置为：`D:\Work\QGroundControl\output\QGC-Debug`
3. 点击 **Run CMake**（应该很快完成）

## 📝 如果仍然卡住

检查 **General Messages** 面板，查看具体卡在哪一步，然后告诉我。
