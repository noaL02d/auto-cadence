;;; cdx_probe.il - read-only probe for Allegro X / APD 25.1
;;; Usage in the Allegro Command window:
;;;   skill load("<path>/cdx_probe.il")
;;;   skill cdxProbe("<path>/out.txt")
;;; Every expression is wrapped in errset so one missing function does not
;;; abort the whole report.

;;; NOTE: axlVersionIdGet and friends return lists or non-strings, so every
;;; value is printed with %L. Using %s aborts fprintf with
;;; "argument #2 should be a string".

(defun cdxLine (f label expr)
  (fprintf f "%L = %L\n" label (errset (eval expr) t))
  )

(defun cdxProbe (outPath)
  (let (f d comps nets)
    (setq f (outfile outPath))
    (fprintf f "probe = cdx_probe.il\n")
    (cdxLine f 'time '(getCurrentTime))
    (cdxLine f 'version '(axlVersionIdGet))
    (setq d (errset (axlDBGetDesign) t))
    (setq d (if d (car d) nil))
    (if d
        (progn
          (fprintf f "design_open = t\n")
          (cdxLine f 'design_name 'd->name)
          (setq comps (errset d->components t))
          (setq comps (if comps (car comps) nil))
          (fprintf f "components_n = %L\n" (length comps))
          (when comps
            (cdxLine f 'comp1_refdes '(car comps)->refdes)
            (cdxLine f 'comp1_name '(car comps)->name)
            )
          (setq nets (errset d->nets t))
          (setq nets (if nets (car nets) nil))
          (fprintf f "nets_n = %L\n" (length nets))
          (when nets
            (cdxLine f 'net1_name '(car nets)->name)
            )
          (fprintf f "layers_n = %L\n" (length (errset (axlDBGetLayers) t)))
          (cdxLine f 'symbols_n '(length (errset d->symbols t)))
          (cdxLine f 'pins_n '(length (errset d->pins t)))
          (cdxLine f 'classes_n '(length (errset d->classes t)))
          (cdxLine f 'dtype 'd->type)
          (cdxLine f 'drc_count '(axlDRCGetCount))
          (cdxLine f 'extents '(axlDBGetExtents))
          )
        (fprintf f "design_open = f\n")
        )
    (fprintf f "end = ok\n")
    (close f)
    (sprintf nil "cdxProbe wrote %L" outPath)
    )
  )
