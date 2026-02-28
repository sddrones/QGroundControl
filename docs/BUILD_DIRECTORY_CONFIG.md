# 构建目录配置说明

## ✅ 已更新构建目录

构建目录已更新为：`D:\Work\QGroundControl\output\QGC-Debug`

## 📝 配置详情

### CMakePresets.json 更新

已添加新的预设配置：
- **名称**: `windows-debug`
- **显示名称**: Windows Debug
- **构建目录**: `${sourceDir}/output/QGC-Debug`
- **生成器**: Visual Studio 17 2022
- **架构**: x64
- **构建类型**: Debug

### 在 Qt Creator 中使用

#### 方法 1：使用预设（如果支持）

1. **Projects → Build Settings**
2. 如果看到 **CMake Presets** 选项，选择 **windows-debug**

#### 方法 2：手动配置

1. **Projects → Build Settings**
2. **Build Directory** 设置为：
   ```
   D:\Work\QGroundControl\output\QGC-Debug
   ```
3. **CMake Variables** 中确保：
   - `CMAKE_PREFIX_PATH` = `D:/Qt/6.10.1/mingw_64`
   - `CMAKE_BUILD_TYPE` = `Debug`
4. **Initial Configuration** 中添加：
   ```
   -G "Visual Studio 17 2022" -A x64
   ```
5. 点击 **Run CMake**

## 🔧 命令行使用

### 使用预设配置
```powershell
cd d:\Work\QGroundControl
cmake --preset windows-debug
```

### 手动配置
```powershell
cd d:\Work\QGroundControl
cmake -S . -B "output\QGC-Debug" `
    -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" `
    -DCMAKE_BUILD_TYPE=Debug `
    -G "Visual Studio 17 2022" `
    -A x64
```

### 构建
```powershell
cmake --build output\QGC-Debug --config Debug --parallel
```

## 📁 目录结构

```
D:\Work\QGroundControl\
├── output\
│   └── QGC-Debug\          # 新的构建目录
│       ├── CMakeCache.txt
│       ├── CMakeFiles\
│       └── ...
├── external\                # 本地依赖
│   ├── ulog_cpp\
│   ├── ParameterRepository\
│   ├── PX4-GPSDrivers\
│   └── SDL_GameControllerDB\
└── ...
```

## ✅ 验证配置

配置成功后，检查：
1. ✅ `output\QGC-Debug\CMakeCache.txt` 存在
2. ✅ 没有错误信息
3. ✅ 可以正常构建

## 💡 提示

- 新的构建目录在项目根目录下的 `output` 文件夹中
- 旧的构建目录 `D:\Work\build\QGC-Debug` 可以删除
- 所有依赖都已配置为使用本地路径，不会再有下载问题
