# GUI 常驻 + TCP 桥接（25.1 实测通过）

目标：Allegro 窗口开着不动，外部程序通过 `127.0.0.1:9030` 随时读写设计，全程不碰键盘鼠标。

## 为什么是这种结构

SKILL 没有任何 TCP API（`cdsIlIpc.dll` 里只有面向子进程管道的 `ipcSend/ipcRecv`，
没有 `ipcOpenSocket`/`ipcListen`）。但它有 `ipcBeginProcess`，能把子进程的
stdin/stdout 接到 SKILL 回调上。于是让 Python 持有 socket，SKILL 只跟管道打交道：

```
client ──TCP 9030──> bridge_helper.py ──stdout──> abDataHandler
                            ^                          │ evalstring
                            └──── ipcWriteProcess ─────┘
```

## 三步启动（一次性准备 + 每个会话两行）

1. 部署到无空格目录（**必须**，见坑 1）：

```powershell
.\deploy_bridge.ps1          # 默认复制到 D:\cdx_bridge
```

2. 打开 Allegro，在 Command 窗口执行：

```skill
skill load("D:/work_space/Research/Junchi Yan/cadence/pcb-editor/02_SKILL/bridge/allegro_bridge.il")
skill abStart()
```

看到 `LISTENING on 127.0.0.1:9030` 即可。

3. 外部调用：

```powershell
python D:\cdx_bridge\bridge_client.py "(length (axlDBGetDesign)->components)"
python D:\cdx_bridge\bridge_client.py --ping
python "…\bridge\bridge_demo.py"          # 跑一遍完整用例
```

## 实测记录（2026-11-20）

```
OK  ping               "pong"
OK  version_id         1795105308
OK  components         56
OK  nets               110
OK  drc                0
OK  first_component    "R5"
OK  create_text        ((dbid:000001D31C96E980) nil)
OK  delete_text        t
ERR bad_expr           ERROR ("lineread/read" … syntax error …)
```

写操作走的是 `axlDBCreateText` → `axlDeleteObject`，创建返回 dbid、删除返回 `t`，
对象已清理，设计文件未改动。完整 JSON 在 `out/bridge_demo.json`。

## 五个坑（都踩过）

**1. 命令路径不能带空格。** `ipcBeginProcess` 按空格切分命令串，
`…/Junchi Yan/…/bridge_helper.py` 会被切成两半，python 立刻退出、端口不监听，
而 SKILL 照样打印 `LISTENING`。本卷没开 8.3 短名，所以必须部署到 `D:\cdx_bridge`。

**2. python 要写绝对路径。** GUI 进程的环境变量里不一定有 python，
`abPython` 默认写死 `D:/software/Python/Python314/python.exe`。

**3. `abStop()` 会抛错且不清句柄。** 之后 `abStart()` 一律回
`already running`。手动 `skill abChild = nil` 再启动。

**4. 关掉 GUI 会留下孤儿 helper。** python 进程继续占着 9030，
下一次 `bind` 失败。清理：`Get-Process python | Stop-Process`，或跑 `supervise.ps1`。

**5. 产品选择对话框会挡住一切自动启动。**
`-s boot.scr` 这种「启动即挂桥接」的写法目前不可用：

- 不带 `-product`：先弹「Cadence 25.1 ALLEGRO Product Choices」，脚本不执行；
- 带 `-product "Allegro X Designer Plus"`：弹
  `This license (or suite), Allegro, does not include the ability to run this program.`
  ——说明 `-product` 要的是内部产品名，不是界面上的显示名。

可行做法：在对话框里勾一次「用作默认值 / Use as default」，之后启动不再询问，
`-s boot.scr` 才有机会生效（这一步尚未验证）。

## 对象模型差异（25.1 实测）

| 表达式 | 结果 |
|---|---|
| `(axlDBGetDesign)->components` | 可用，56 项 |
| `(axlDBGetDesign)->nets` | 可用，110 项 |
| `(axlDBGetDesign)->texts` | `nil`（不是空表，是属性名不对） |
| `(axlDBGetDesign)->lines` / `->pins` | `0` |
| `axlDBGetLayers()` | `*Error* undefined function` |

写文本的签名是四参数：`(axlDBCreateText text x:y "2" "CLASS/SUBCLASS")`，
第三参是 textBlock，不是图层——这一点在 `share/pcb/examples/skill/file/axltdesign2.il` 里有例子。

## 边界

- 只绑 `127.0.0.1`，不暴露到局域网。
- 一次一条命令，SKILL 单线程，没有队列；并发请求请在外层串行化。
- 响应会压成一行（`abFlatten`），换行会永久打乱协议。
- 每条表达式都在 `errset` 里，错误以 `ERROR ...` 返回，不会带崩 Allegro。
- 写操作务必在副本上做，并在前后对比器件数与 `axlDRCGetCount()`。
