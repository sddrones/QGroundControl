# 快速修复 ulog_cpp 克隆错误

## ✅ 好消息

测试显示您的 Git 可以正常访问 GitHub，所以问题可能是：
1. CMake 缓存问题
2. 构建目录权限问题
3. CPM 下载过程中的临时问题

## 🚀 快速解决方案

### 步骤 1：清理构建目录

在 PowerShell 中运行：
```powershell
cd d:\Work\QGroundControl
Remove-Item -Recurse -Force "D:\Work\build\Windows-Debug" -ErrorAction SilentlyContinue
```

### 步骤 2：手动预下载 ulog_cpp（推荐）

在 PowerShell 中运行：
```powershell
cd d:\Work\QGroundControl

# 创建依赖目录
New-Item -ItemType Directory -Force -Path "build\_deps\ulog_cpp" | Out-Null

# 克隆 ulog_cpp
cd build\_deps\ulog_cpp
git clone https://github.com/PX4/ulog_cpp.git .
git checkout v1.0.1
cd ..\..\..
```

### 步骤 3：在 Qt Creator 中重新配置

1. 打开 Qt Creator
2. 进入 **Projects** 模式
3. 在 **Build Settings** 中：
   - 确保选择了正确的 Kit（Windows Desktop，不是 Android）
   - 点击 **Run CMake** 或 **Re-configure with Initial Parameters**

### 步骤 4：如果仍然失败，修改 CMakeLists.txt

编辑 `src\AnalyzeView\CMakeLists.txt`，找到：

```cmake
CPMAddPackage(
    NAME ulog_cpp
    GITHUB_REPOSITORY PX4/ulog_cpp
    GIT_TAG v1.0.1
)
```

替换为：

```cmake
# 使用预下载的本地路径
if(EXISTS "${CMAKE_SOURCE_DIR}/build/_deps/ulog_cpp")
    set(ulog_cpp_SOURCE_DIR "${CMAKE_SOURCE_DIR}/build/_deps/ulog_cpp")
    CPMAddPackage(
        NAME ulog_cpp
        SOURCE_DIR ${ulog_cpp_SOURCE_DIR}
    )
else()
    # 回退到从 GitHub 下载
    CPMAddPackage(
        NAME ulog_cpp
        GITHUB_REPOSITORY PX4/ulog_cpp
        GIT_TAG v1.0.1
    )
endif()
```

## 🔧 替代方案：使用 CPM 缓存

如果 CPM 有缓存问题，可以设置 CPM 缓存目录：

在 Qt Creator 的 **CMake Variables** 中添加：
- **Name**: `CPM_SOURCE_CACHE`
- **Value**: `D:/Work/cpm_cache`

## 📝 验证步骤

1. ✅ 手动克隆成功：`Test-Path "build\_deps\ulog_cpp\.git"`
2. ✅ 清理构建目录
3. ✅ 在 Qt Creator 中重新配置
4. ✅ 查看 General Messages，确认没有克隆错误

## ⚡ 一键修复脚本

将以下内容保存为 `fix-ulog-cpp.ps1` 并运行：

```powershell
# 修复 ulog_cpp 克隆问题
cd d:\Work\QGroundControl

# 清理旧的构建目录
Write-Host "清理构建目录..."
Remove-Item -Recurse -Force "D:\Work\build\Windows-Debug" -ErrorAction SilentlyContinue

# 创建依赖目录并克隆
Write-Host "下载 ulog_cpp..."
New-Item -ItemType Directory -Force -Path "build\_deps\ulog_cpp" | Out-Null
cd build\_deps\ulog_cpp
if (-not (Test-Path ".git")) {
    git clone https://github.com/PX4/ulog_cpp.git .
    git checkout v1.0.1
}
cd ..\..\..

Write-Host "完成！现在可以在 Qt Creator 中重新配置项目。"
```
