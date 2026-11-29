# 数据模型与对象访问

## 对象层次

```text
Design
 ├─ Components（REFDES、device、footprint、layer、placement）
 ├─ Nets（pins、clines、vias、ratsnest）
 ├─ Shapes（copper、keepout、plane）
 ├─ Constraints（spacing/physical/electrical/region）
 ├─ DRC errors
 └─ Layers / Subclasses / Texts / Symbols
```

## SKILL 访问

常用入口：

- `axlDBGetDesign()`：设计对象。
- `axlDBGetDesign()->components` / `->nets`：列表属性。
- `axlDRCGetCount()` / `axlDRCUpdate()`：DRC 状态。
- `axlDBCreateText()`、`axlDeleteObject()`：写测试的最小对象。

## 类型坑

SKILL 的属性常返回 list，不是 string。格式化必须用 `%L`；用 `%s` 会报 `argument #2 should be a string` 并中断脚本。单个失败查询用 `errset` 包裹，否则整批探针会停在第一处异常。

## 实测结果

`cds_routed_25.1.brd` 读到 56 components、110 nets、0 DRC；`fulladd_placed_swp.mcm` 读到 4 components、18 nets、0 DRC。桥接测试能创建/删除文本，证明读写对象模型可用。
