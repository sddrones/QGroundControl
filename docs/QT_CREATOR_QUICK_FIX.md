# Qt Creator 快速修复指南

## 🔴 当前错误

1. `Could not find toolchain file: /lib/cmake/Qt6/qt.toolchain.cmake`
2. `CMake was unable to find a build program corresponding to "Ninja"`

## ✅ 快速修复（3 步）

### 步骤 1：设置环境变量

**Tools → Options → Kits**
- 选择您的 Kit
- **Environment** → **Change**
- 添加：`QT_ROOT_DIR = D:\Qt\6.10.1\mingw_64`

### 步骤 2：配置 CMake

**Projects → Build Settings → CMake**
- **CMake Variables** 中设置：
  - `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
- **Initial Configuration** 中添加：
  ```
  -G "Visual Studio 17 2022" -A x64
  ```

### 步骤 3：重新配置

- 更改 **Build Directory** 为：`D:\Work\build\QGC-Debug`
- 点击 **Run CMake**

## ✅ 完成！

配置成功后应该可以正常构建了。
