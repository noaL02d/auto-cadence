# SKILL 使用说明

## 三步

1. GUI 打开目标板。
2. 命令窗口执行：

```skill
skill load("D:/work_space/Research/Junchi Yan/cadence/_shared/scripts/cdx_probe.il")
skill cdxProbe("D:/work_space/Research/Junchi Yan/cadence/pcb-editor/02_SKILL/out/skill_probe_cds_routed.txt")
```

3. 查看 `out\skill_probe_cds_routed.txt`。

## 输出样例

```text
probe = cdx_probe.il
time = ("Nov 19 22:49:43 2026")
version = (1795099783)
design_open = t
design_name = (nil)
components_n = 56
comp1_name = ("R5")
nets_n = 110
net1_name = ("VCC")
drc_count = (0)
end = ok
```

## 三个坑

**`%s` 会炸**：`axlVersionIdGet`、`d->name` 返回 list/nil，`fprintf` 用 `%s` 会报
`argument #2 should be a string` 并中断脚本。统一用 `%L`。

**`design_name` 是 nil**：`d->name` 在 25.1 上取不到名字，改用窗口标题或 `axlDBGetDesign()` 的其他属性。

**每条表达式都要 `errset`**：不同产品（PCB / APD）对象模型不同，单点失败不能让整份报告丢。

## 已验证可用的函数

`axlVersionIdGet`、`axlDBGetDesign`、`d->components`、`d->nets`、`component->name`、`net->name`、`axlDRCGetCount`

## 未验证（下一步）

写操作：`axlDBCreateText`、建板框、放件、布线、保存。写操作必须在副本上做，并保留原始文件。
