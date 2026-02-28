# 解决 ulog_cpp 克隆失败错误

## 🔴 问题分析

从错误信息看到5个相关错误：
1. **Failed to clone repository: 'https://github.com/PX4/ulog_cpp.git'** - 主要问题
2. **ninja: build stopped: subcommand failed** - 连锁反应
3. **Build step for ulog_cpp failed: 1** - 连锁反应
4. **CMake command terminated with exit code 1** - 连锁反应
5. **CMake project configuration failed** - 连锁反应

**根本原因**：无法从 GitHub 克隆 `ulog_cpp` 依赖库。

## ✅ 解决方案

### 方案 1：检查网络和 Git 配置（最常见）

#### 步骤 1：测试 GitHub 连接

在 PowerShell 中运行：
```powershell
# 测试 GitHub 连接
git ls-remote https://github.com/PX4/ulog_cpp.git

# 如果失败，尝试直接访问
Test-NetConnection github.com -Port 443
```

#### 步骤 2：配置 Git 代理（如果需要）

如果您使用代理：

```powershell
# HTTP 代理
git config --global http.proxy http://proxy.example.com:8080
git config --global https.proxy http://proxy.example.com:8080

# 或者 SOCKS5 代理
git config --global http.proxy socks5://proxy.example.com:1080
git config --global https.proxy socks5://proxy.example.com:1080

# 取消代理（如果不需要）
git config --global --unset http.proxy
git config --global --unset https.proxy
```

#### 步骤 3：配置 Git SSL 验证（如果 SSL 证书问题）

```powershell
# 临时禁用 SSL 验证（不推荐，仅用于测试）
git config --global http.sslVerify false

# 如果问题解决，应该重新启用并配置正确的证书
git config --global http.sslVerify true
```

### 方案 2：手动下载并配置 ulog_cpp

如果网络问题无法解决，可以手动下载：

#### 步骤 1：手动克隆仓库

```powershell
cd d:\Work\QGroundControl
mkdir -p build\_deps
cd build\_deps
git clone https://github.com/PX4/ulog_cpp.git
cd ulog_cpp
git checkout v1.0.1
cd ..\..
```

#### 步骤 2：修改 CMakeLists.txt 使用本地路径

编辑 `src\AnalyzeView\CMakeLists.txt`，将：

```cmake
CPMAddPackage(
    NAME ulog_cpp
    GITHUB_REPOSITORY PX4/ulog_cpp
    GIT_TAG v1.0.1
)
```

改为：

```cmake
# 使用本地路径
set(ulog_cpp_DIR "${CMAKE_SOURCE_DIR}/build/_deps/ulog_cpp")
find_package(ulog_cpp REQUIRED)
```

或者使用 CPM 的本地路径选项：

```cmake
CPMAddPackage(
    NAME ulog_cpp
    SOURCE_DIR "${CMAKE_SOURCE_DIR}/build/_deps/ulog_cpp"
)
```

### 方案 3：使用镜像或替代源

#### 使用 Gitee 镜像（如果在中国）

1. 手动克隆 Gitee 镜像：
```powershell
cd d:\Work\QGroundControl\build\_deps
git clone https://gitee.com/mirrors/ulog_cpp.git
cd ulog_cpp
git checkout v1.0.1
```

2. 然后使用方案 2 的步骤 2 配置本地路径。

### 方案 4：配置 CMake 使用系统 Git 和代理

在 Qt Creator 中：

1. **Tools → Options → Version Control → Git**
   - 确保 Git 路径正确
   - 检查 Git 配置

2. **在 CMake 配置中添加环境变量**：
   - 在 **Build Settings → CMake → Environment** 中添加：
     ```
     HTTP_PROXY=http://proxy.example.com:8080
     HTTPS_PROXY=http://proxy.example.com:8080
     ```
   - 或设置 Git 环境变量：
     ```
     GIT_HTTP_PROXY=http://proxy.example.com:8080
     GIT_HTTPS_PROXY=http://proxy.example.com:8080
     ```

### 方案 5：临时禁用 ulog_cpp（不推荐）

如果暂时不需要日志分析功能，可以临时禁用：

编辑 `src\AnalyzeView\CMakeLists.txt`，注释掉：

```cmake
# CPMAddPackage(
#     NAME ulog_cpp
#     GITHUB_REPOSITORY PX4/ulog_cpp
#     GIT_TAG v1.0.1
# )

# target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ulog_cpp::ulog_cpp)
```

**注意**：这会导致日志分析功能不可用。

## 🔧 详细操作步骤（推荐方案 1）

### 1. 检查网络连接

```powershell
# 测试 GitHub 连接
ping github.com
Test-NetConnection github.com -Port 443
```

### 2. 测试 Git 克隆

```powershell
# 测试克隆
git clone https://github.com/PX4/ulog_cpp.git test_clone
# 如果成功，删除测试目录
Remove-Item -Recurse -Force test_clone
```

### 3. 配置 Git（如果需要）

```powershell
# 查看当前 Git 配置
git config --global --list

# 如果需要设置代理
git config --global http.proxy http://your-proxy:port
git config --global https.proxy http://your-proxy:port
```

### 4. 清理并重新配置

在 Qt Creator 中：

1. **删除构建目录**：`D:\Work\build\Windows-Debug`
2. **重新配置项目**
3. 查看 **General Messages** 输出，确认 ulog_cpp 是否成功下载

## 📝 验证修复

配置成功后，您应该看到：

1. ✅ 没有 "Failed to clone repository" 错误
2. ✅ CMake 配置成功完成
3. ✅ 在构建目录的 `_deps` 文件夹中看到 `ulog_cpp` 目录
4. ✅ 可以正常构建项目

## ⚠️ 常见问题

### Q1: 仍然无法克隆，显示 "SSL certificate problem"？

**解决**：
```powershell
# 临时解决方案（不推荐用于生产环境）
git config --global http.sslVerify false

# 更好的解决方案：更新 CA 证书
# 下载最新的 ca-bundle.crt 并配置
git config --global http.sslCAInfo "path/to/ca-bundle.crt"
```

### Q2: 显示 "Connection timed out"？

**解决**：
1. 检查防火墙设置
2. 检查网络连接
3. 尝试使用 VPN 或代理
4. 使用方案 2 手动下载

### Q3: 显示 "Repository not found"？

**解决**：
1. 确认仓库 URL 正确：`https://github.com/PX4/ulog_cpp.git`
2. 检查是否有访问权限问题
3. 尝试使用浏览器访问该 URL

## 🎯 快速修复清单

- [ ] 测试 GitHub 连接：`git ls-remote https://github.com/PX4/ulog_cpp.git`
- [ ] 检查 Git 代理配置
- [ ] 如果网络问题，使用方案 2 手动下载
- [ ] 清理构建目录并重新配置
- [ ] 查看 General Messages 确认成功
