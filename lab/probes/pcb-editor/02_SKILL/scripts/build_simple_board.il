;;; build_simple_board.il  —  草稿，尚未在 25.1 上完整验证
;;;
;;; 目标：从零建一块最小板（50x30 mm 板框 + 2 个器件 + 2 条网络 + 2 段走线）。
;;; 已验证的部分只有 cdx_probe.il 里的只读函数；下面的写操作 API 需要先在
;;; GUI 会话里逐条试，确认签名后再串成完整流程。
;;;
;;; 使用前提：
;;;   1. 新建设计（File > New），不要在样本板上跑；
;;;   2. 先把默认单位设为毫米：axlShell("setwindow form.options") 或 UI 设置；
;;;   3. 每步失败都会写进 build.log，便于定位。

(defun csbLog (port fmt . args)
  (apply 'fprintf port fmt args)
  )

(defun csbStep (port label expr)
  (let (res)
    (setq res (errset (eval expr) t))
    (if res
        (csbLog port "%L OK  %L\n" label (car res))
        (csbLog port "%L ERR %L\n" label expr)
        )
    res
    )
  )

(defun csbBuild (logPath)
  (let (p)
    (setq p (outfile logPath))
    (csbLog p "build_simple_board start %L\n" (getCurrentTime))

    ;; --- 1. 板框 50 x 30 mm（单位 um，1 mm = 1000 um）---
    ;; 待确认：axlDBCreateShape 的坐标参数是 list 还是 bBox
    (csbStep p 'outline
      '(axlDBCreateShape (list 0 0) (list 50000 30000)
                         "BOARD GEOMETRY/OUTLINE" "shape" nil))

    ;; --- 2. 放器件（需要先把样本 symbols 目录加进 padpath）---
    ;; 待确认：axlDBCreateSymbol 的参数顺序与 mirror 参数
    (csbStep p 'place_R1
      '(axlDBCreateSymbol "smdres" (list 10000 15000) nil nil nil))
    (csbStep p 'place_C1
      '(axlDBCreateSymbol "cap400" (list 25000 15000) nil nil nil))

    ;; --- 3. 网络 ---
    ;; 待确认：axlDBCreateNet 是否存在，或走 netin（网表导入）更稳
    (csbStep p 'net_N1 '(axlDBCreateNet "N1"))

    ;; --- 4. 走线（单位与栅格必须与板框一致）---
    ;; 待确认：axlDBCreatePath 需要 cline seg 结构，建议先用 GUI 画一条再 dump 结构
    (csbStep p 'route_N1
      '(axlDBCreatePath (list (list 10000 15000) (list 25000 15000))
                        "ETCH/TOP" 150 nil))

    (csbLog p "build_simple_board end\n")
    (close p)
    (sprintf nil "csbBuild wrote %L" logPath)
    )
  )

;;; 下一步验证顺序建议：
;;;   (axlDBCreateText "T" (list 0 0) "BOARD GEOMETRY/SILKSCREEN_TOP")   ; 最简写操作
;;;   (axlDBCreateShape ...)                                               ; 板框
;;;   (axlDBCreateSymbol ...)                                              ; 放件
;;;   最后才是 axlDBCreatePath                                             ; 布线
;;; 每步都要在副本上做，并在会话结束时对比 axlDRCGetCount() 与器件数。
