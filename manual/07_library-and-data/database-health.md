# 数据库体检

## DB Doctor

CLI 样本：

```powershell
dbdoctor.exe -check_only -no_backup design.brd
```

结果：`1 warnings, 0 errors detected, 0 errors could be fixed.`；同时提示 `Run batch DRC to correctly regenerate DRC errs.`。退出码为 1，所以不能用 0/1 简单判断“好坏”。

修复模式 `-drc -outfile ...` 会产生新文件；必须在副本上执行并对比前后数据库。

## 升级

`allegro_uprev.exe design.brd design_up.brd` 生成升级副本。旧板在 25.1 直接打开可能静默回到 Start Page，先升级副本是稳妥路径。

## Viewer

`allegro_free_viewer.exe` 启动标题带 `(Read only)`，适合做只读检查；不能替代编辑器的保存/约束验证。
