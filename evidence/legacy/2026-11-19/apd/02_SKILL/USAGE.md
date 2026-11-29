# APD 的 SKILL

与 PCB Editor 共用同一份 `_shared\scripts\cdx_probe.il`。

```skill
skill load("D:/work_space/Research/Junchi Yan/cadence/_shared/scripts/cdx_probe.il")
skill cdxProbe("D:/work_space/Research/Junchi Yan/cadence/apd/02_SKILL/out/skill_probe_fulladd_swp.txt")
```

## 输出样例

```text
components_n = 4
comp1_name = ("U3")
nets_n = 18
net1_name = ("VCC")
drc_count = (0)
```

## 差异

- `design_name` 同样取不到（nil）。
- APD 没有 `Board Geometry`，对应概念是 `Substrate Geometry`，层名是 `Surface/Base` 而不是 `Top/Bottom`。
- 器件对象是封装里的 die/gate，不是板上的 refdes，所以 `->refdes` 为 nil。
