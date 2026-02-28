# 检查构建错误

## 🔴 构建失败

构建进行了 30 多分钟后失败，但没有显示具体错误信息。

## ✅ 检查错误的方法

### 方法 1：在 Qt Creator 中查看详细错误

1. **打开 General Messages 面板**：
   - 在 Qt Creator 底部，切换到 **General Messages** 标签
   - 或菜单：**View → Views → General Messages**

2. **查看构建输出**：
   - 滚动到底部，查找红色错误信息
   - 查找包含 "error"、"Error"、"failed" 的行

3. **复制错误信息**：
   - 选中错误行，复制（`Ctrl+C`）
   - 发送给我以便诊断

### 方法 2：使用命令行查看详细错误

在 PowerShell 中运行：

```powershell
cd D:\Work\QGroundControl
cmake --build output\QGC-Debug --config Debug 2>&1 | Tee-Object -FilePath build-errors.log
```

然后查看 `build-errors.log` 文件中的错误。

### 方法 3：检查特定目标的错误

```powershell
cd D:\Work\QGroundControl\output\QGC-Debug
# 查看最近的错误
Get-ChildItem -Recurse -Filter "*.log" | Sort-Object LastWriteTime -Descending | Select-Object -First 5
```

## 🔍 常见构建错误

### 1. 链接错误（Linker errors）
- 通常以 `LNK` 开头
- 例如：`LNK2001: unresolved external symbol`

### 2. 编译错误（Compile errors）
- 通常以 `C` 开头
- 例如：`C2065: undeclared identifier`

### 3. 文件缺失错误
- 例如：`fatal error C1083: Cannot open include file`

### 4. 权限错误
- 例如：`Access is denied`

## 📝 下一步

请提供以下信息：

1. **完整的错误信息**（从 General Messages 面板复制）
2. **失败的目标**（如果有显示）
3. **构建到哪一步失败**（从输出看，liblzma 已成功编译）

## 💡 临时解决方案

如果错误太多，可以尝试：

1. **清理并重新构建**：
   ```powershell
   cd D:\Work\QGroundControl
   cmake --build output\QGC-Debug --target clean --config Debug
   cmake --build output\QGC-Debug --config Debug
   ```

2. **只构建主目标**（跳过测试）：
   ```powershell
   cmake --build output\QGC-Debug --target QGroundControl --config Debug
   ```
