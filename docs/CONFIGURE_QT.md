# Qt 配置说明

## 当前状态
- ✅ Qt 6.10.1 MinGW 版本已安装
- ✅ 所有必需的 Qt 组件已安装
- ⚠️ 项目推荐使用 MSVC 2022 版本的 Qt

## 推荐方案：安装 MSVC 版本的 Qt

### 步骤：
1. 打开 Qt Maintenance Tool
2. 选择"添加或移除组件"
3. 展开 `Qt 6.10.1` → `MSVC 2022 64-bit`
4. 安装以下模块（与 MinGW 版本相同的模块）：
   - Qt Charts
   - Qt Location
   - Qt Positioning
   - Qt Sensors
   - Qt TextToSpeech
   - Qt SCXML
   - Qt HTTP Server
   - Qt 5 Compatibility Module
   - 以及其他所有 Additional Libraries

### 配置环境变量：
```powershell
$env:QT_ROOT_DIR = "D:\Qt\6.10.1\msvc2022_64"
```

### 使用预设配置：
```powershell
cmake --preset Windows
cmake --build --preset Windows
```

## 方案 2：继续使用 MinGW 版本

### 需要安装的工具：
1. **Ninja 构建工具**：
   ```powershell
   # 使用 Chocolatey
   choco install ninja
   
   # 或手动下载：https://github.com/ninja-build/ninja/releases
   ```

2. **MinGW 工具链**（如果 Qt 的 MinGW 版本不包含编译器）

### 配置命令：
```powershell
# 设置环境变量
$env:QT_ROOT_DIR = "D:\Qt\6.10.1\mingw_64"

# 使用预设配置
cmake --preset windows-mingw
cmake --build --preset windows-mingw
```

## 验证配置

运行以下命令验证 Qt 配置：
```powershell
cmake -S . -B build-test -DCMAKE_PREFIX_PATH="D:/Qt/6.10.1/mingw_64" --no-warn-unused-cli
```

检查 CMakeCache.txt 中所有 Qt6 组件是否都找到。
