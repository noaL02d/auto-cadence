;;; SKILL entry points used by run_one.ps1 (editor tasks).

(defun cdxTaskInfo (outPath)
  (let (p d)
    (setq d (axlDBGetDesign))
    (setq p (outfile outPath "w"))
    (fprintf p "components=%d\n" (length d->components))
    (fprintf p "nets=%d\n" (length d->nets))
    (fprintf p "drc=%d\n" (axlDRCGetCount))
    (close p)
    t
    )
  )

(defun cdxTaskDrc (outPath)
  (let (p d n)
    (setq d (axlDBGetDesign))
    (axlDRCUpdate)
    (setq n (axlDRCGetCount))
    (setq p (outfile outPath "w"))
    (fprintf p "components=%d\n" (length d->components))
    (fprintf p "nets=%d\n" (length d->nets))
    (fprintf p "drc=%d\n" n)
    (close p)
    t
    )
  )
