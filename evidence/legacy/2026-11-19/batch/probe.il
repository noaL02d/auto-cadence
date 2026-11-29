;;; cdxBatchProbe — minimal headless smoke test for allegro.exe.
;;; Writes object counts to a text file so success is observable from outside.
(defun cdxBatchProbe (outPath)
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
