# APD/SiP 数据模型与互连

## 对象

| 对象 | 作用 | 输入 | 输出 |
|---|---|---|---|
| Die | 裸片/堆叠 | Die 定义、坐标/朝向 | 3D 堆叠 |
| Bond Finger | 键合指 | 基板/封装层 | 键合目标 |
| Bond Wire | 引线键合 | pad/finger、线弧参数 | Wirebond 几何 |
| Bump/RDL | Flip-chip 互连 | bump map、die pad | 凸点/RDL |
| Ball/BGA | 球阵列 | ball map、间距 | 封装引脚 |
| Cavity | 腔体 | 叠层、开口 | 3D 腔体 |

## 输入输出契约

封装工程需要同目录的器件、ECO、符号和库。只拿 `.mcm` 可能空画布。输出不仅是数据库，还包括基板制造、装配和 3D 交换。

## 注意

- Die 朝向、原点和 bond pad 命名必须一致。
- 键合线弧/跨线/间距是 DRC 主要来源。
- Bump/BGA 阵列与 escape 需要协同。
- 封装规则与板级规则不能直接互换。
