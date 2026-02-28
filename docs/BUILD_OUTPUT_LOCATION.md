# 构建输出文件位置

## 📁 构建输出目录

根据 CMake 配置，构建输出文件位置如下：

### Debug 构建

**构建目录**：`D:\Work\QGroundControl\output\QGC-Debug`

**可执行文件位置**：
```
D:\Work\QGroundControl\output\QGC-Debug\Debug\QGroundControl.exe
```

**库文件位置**：
```
D:\Work\QGroundControl\output\QGC-Debug\Debug\lib\
```

### Release 构建（如果配置了）

**构建目录**：`D:\Work\QGroundControl\output\QGC-Release`（或类似）

**可执行文件位置**：
```
D:\Work\QGroundControl\output\QGC-Release\Release\QGroundControl.exe
```

## 🔍 查找可执行文件

### 方法 1：在文件管理器中

1. 打开：`D:\Work\QGroundControl\output\QGC-Debug\Debug\`
2. 查找：`QGroundControl.exe`

### 方法 2：使用 PowerShell

```powershell
cd D:\Work\QGroundControl\output\QGC-Debug\Debug
Get-ChildItem QGroundControl.exe
```

### 方法 3：在 Qt Creator 中

构建完成后：
1. 在 **Projects** 面板中
2. 展开 **Run Settings**
3. 查看 **Executable** 路径

## 📝 Visual Studio 生成器的输出结构

使用 Visual Studio 17 2022 生成器时，输出结构为：

```
output\QGC-Debug\
├── Debug\                    # Debug 配置的输出
│   ├── QGroundControl.exe    # 主可执行文件
│   ├── QGroundControl.pdb    # 调试符号文件
│   └── lib\                  # 库文件
├── Release\                  # Release 配置的输出（如果构建了）
│   ├── QGroundControl.exe
│   └── ...
├── CMakeCache.txt
├── CMakeFiles\
└── ...
```

## 🚀 运行程序

### 方法 1：直接运行

双击：
```
D:\Work\QGroundControl\output\QGC-Debug\Debug\QGroundControl.exe
```

### 方法 2：在 Qt Creator 中运行

1. 点击 **运行** 按钮（绿色三角形）
2. 或按 `Ctrl+R`

### 方法 3：命令行运行

```powershell
cd D:\Work\QGroundControl\output\QGC-Debug\Debug
.\QGroundControl.exe
```

## ⚠️ 注意事项

1. **依赖 DLL**：首次运行时可能需要 Qt 和 GStreamer 的 DLL
   - Qt DLL：`D:\Qt\6.10.1\mingw_64\bin\`
   - GStreamer DLL：`d:\Dev\gstreamer\1.0\msvc_x86_64\bin\`

2. **Qt 部署工具**：项目配置了 Qt 部署脚本，构建完成后会自动复制所需的 Qt DLL

3. **GStreamer 插件**：如果使用视频功能，需要 GStreamer 插件在正确路径

## 📋 安装目录（如果执行了 install）

如果运行了 `cmake --install`，文件会安装到：

```
D:\Work\QGroundControl\output\QGC-Debug\staging\
├── bin\
│   └── QGroundControl.exe
└── lib\
```

## ✅ 验证构建成功

构建成功后，检查：
- ✅ `output\QGC-Debug\Debug\QGroundControl.exe` 存在
- ✅ 文件大小合理（通常几十到几百 MB）
- ✅ 可以双击运行（可能需要先设置 PATH 或复制 DLL）
