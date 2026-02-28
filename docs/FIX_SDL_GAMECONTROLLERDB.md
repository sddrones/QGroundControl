# 修复 sdl_gamecontrollerdb 卡住问题

## 🔴 问题

命令行构建卡在 `sdl_gamecontrollerdb` 很久，虽然 `external\SDL_GameControllerDB\gamecontrollerdb.txt` 文件存在。

## 🔍 原因

当使用 `CPMAddPackage` 的 `SOURCE_DIR` + `DOWNLOAD_ONLY` 组合时，CPM 仍然会：
1. 创建 subbuild 目录
2. 执行一些内部操作
3. 可能导致卡住或很慢

对于 `sdl_gamecontrollerdb` 这种只需要一个文本文件的包，不需要通过 CPM 处理。

## ✅ 修复

已修改 `src/Joystick/CMakeLists.txt`：
- 如果本地文件存在，**直接使用路径**，不通过 CPM
- 只有在本地文件不存在时，才通过 CPM 从 GitHub 下载

## 🚀 使用修复后的配置

### 步骤 1：清理旧的构建目录

```powershell
cd d:\Work\QGroundControl
Remove-Item -Recurse -Force "output\QGC-Debug\_deps\sdl_gamecontrollerdb*" -ErrorAction SilentlyContinue
```

### 步骤 2：重新配置

```powershell
cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64
```

现在应该**很快**完成，因为：
- ✅ `sdl_gamecontrollerdb` 直接使用本地路径，不创建 subbuild
- ✅ 其他依赖也已下载到 `external` 目录

## ✅ 验证

配置时应该看到：
```
-- Using local sdl_gamecontrollerdb from D:/Work/QGroundControl/external/SDL_GameControllerDB
```

并且**不会**创建 `_deps\sdl_gamecontrollerdb-subbuild` 目录。

## 📝 技术说明

对于只需要文件（不需要构建）的依赖：
- **直接使用路径**比通过 CPM 更快
- 避免不必要的 subbuild 创建
- 减少配置时间
