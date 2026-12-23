# qya-core

`qya-core` 是纯 C++ 业务逻辑库，不依赖 UI 和 Windows 平台接口，提供设置、桌面整理、分类、搜索、便签、护眼和输入等核心能力。

## 模块组成

| 模块 | 说明 |
| --- | --- |
| `base` | 公共类型与工具函数 |
| `settings` | 应用设置读写模型 |
| `desktop` | 桌面文件与桌面整理逻辑 |
| `category` | 文件分类规则 |
| `search` | 搜索条件、结果模型与索引逻辑 |
| `notes` | 便签、待办与日历数据 |
| `privacy` | 隐私打码区域计算 |
| `input` | 输入相关逻辑 |

## 系统要求

- CMake 3.24 及以上
- Visual Studio 2022（当前构建配置）
- C++17

## 构建

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

构建产物位于 `build/bin/Release/`。

## 测试

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## 目录结构

```text
base/          基础类型
settings/      设置
desktop/       桌面与桌面整理
category/      文件分类
search/        搜索
notes/         便签与待办
privacy/       隐私处理
input/         输入
include/       对外头文件
tests/         测试
```

## 许可证

Apache License 2.0，详见 [LICENSE](LICENSE)。