# pkgtool-lib

Pkgtool 系列的公共软件包仓库，可作为 Pkgtool Gen3 的云端软件包市场源。

## 仓库结构

```text
pkgtool-market.json
<package-name>-<version>/
  pkgtool-package.pk3project
  include/
  src/
  ...
```

- `pkgtool-market.json` 描述仓库名称和软件包根目录。
- 根目录直接使用 `<包名>-<版本号>` 命名软件包目录。
- 每个目录内部与本地 `libraries/<包名>` 的软件包本体格式完全一致。
- `pkgtool-package.pk3project` 是每个软件包的权威清单。
- `.pkgtool/`、历史记录和本地 Git 元数据不会发布到公共仓库。

## 客户端策略

Pkgtool 客户端会把扫描结果保存为本地软件包列表，并与本地已安装软件包进行比对：

- 本地不存在对应包：显示为可安装。
- 软件包版本或来源提交发生变化：显示为可更新。
- 包版本与来源提交均一致：显示为已是最新。

安装后，软件包会进入本地 `libraries/` 目录，并作为 `mature/public` 软件包登记。
