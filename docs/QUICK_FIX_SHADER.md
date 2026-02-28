# 快速修复着色器构建错误

## ✅ 已修复

已临时禁用 GLES 特定的着色器生成，以避免依赖错误。

## 🚀 下一步

### 1. 重新配置 CMake

在 Qt Creator 中：
- 点击 **Run CMake** 按钮
- 或使用菜单：**Build → Run CMake**

或使用命令行：
```powershell
cd D:\Work\QGroundControl
cmake -S . -B "output\QGC-Debug"
```

### 2. 重新构建

在 Qt Creator 中：
- 点击构建按钮（`Ctrl+B`）

或使用命令行：
```powershell
cmake --build output\QGC-Debug --config Debug
```

## ⚠️ 注意

这个修复是临时的。如果基础着色器文件（如 `RGBA.frag.qsb`）仍然没有生成，可能需要：

1. **检查 Qt ShaderTools 是否正确安装**
2. **检查着色器源文件路径是否正确**
3. **查看构建日志中的着色器编译错误**

## 📝 如果仍然失败

如果构建时仍然出现着色器相关错误，请：

1. **查看完整的错误信息**（从 General Messages 面板）
2. **检查 `.qsb` 目录**：
   ```powershell
   Get-ChildItem "D:\Work\QGroundControl\output\QGC-Debug\src\VideoManager\VideoReceiver\GStreamer\gstqml6gl\.qsb"
   ```
3. **发送错误信息给我**以便进一步诊断
