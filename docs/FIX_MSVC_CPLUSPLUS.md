# 修复 MSVC C++17 编译错误

## 🔴 问题

构建时出现错误：
```
error C1189: #error: "Qt requires a C++17 compiler, and a suitable value for __cplusplus. On MSVC, you must pass the /Zc:__cplusplus option to the compiler."
```

## ✅ 已修复

已在 `cmake/Toolchain.cmake` 中添加了 `/Zc:__cplusplus` 编译器选项。

## 📝 修复内容

在 `cmake/Toolchain.cmake` 的 MSVC 部分添加了：
```cmake
# Qt 6.10.1 requires C++17 and /Zc:__cplusplus for MSVC to correctly set __cplusplus macro
add_compile_options(/Zc:__cplusplus)
```

## 🚀 下一步

1. **重新配置 CMake**：
   - 在 Qt Creator 中点击 **Run CMake**
   - 或使用命令行：
     ```powershell
     cmake -S . -B "output\QGC-Debug"
     ```

2. **重新构建**：
   - 在 Qt Creator 中点击构建按钮
   - 或使用命令行：
     ```powershell
     cmake --build output\QGC-Debug --config Debug
     ```

## ⚠️ 其他问题

如果仍然遇到 `mavlink` 的 `pymavlink/requirements.txt` 错误，需要初始化 mavlink 的 submodule：

```powershell
cd D:\Work\QGroundControl\external\mavlink
git submodule update --init --recursive
```

如果 mavlink 不是 git 仓库，可以手动下载 pymavlink：
1. 访问：https://github.com/ardupilot/pymavlink
2. 下载并解压到 `D:\Work\QGroundControl\external\mavlink\pymavlink`
