;;; cdx_route.il — minimal geometric router driven through the TCP bridge.
;;;
;;; Connects the pins of each net with an L-shaped (or straight) cline on one
;;; layer. No DRC awareness, no vias — enough to show an automated, repeatable
;;; routing pass over several boards.
;;;
;;;   (load "…/cdx_route.il")
;;;   (cdxRouteBoard)                 -> (nets N segments M)
;;;   (cdxRouteBoardEx nil "ETCH/BOTTOM")

;; Collect (netKey x y) triples for every pin that has both a net and xy.
(defun cdxPinList ()
  (let (out d comps cc pins pin net xy key)
    (setq out nil)
    (setq d (axlDBGetDesign))
    (setq comps d->components)
    (foreach cc comps
      (setq pins cc->pins)
      (foreach pin pins
        (setq net pin->net)
        (setq xy pin->xy)
        (when (and net xy)
          (setq key (sprintf nil "%L" net))
          (setq out (cons (list key (car xy) (cadr xy)) out))
          )
        )
      )
    out
    )
  )

;; Pick up to two pins per net and connect them.
(defun cdxRouteBoardEx (width layer)
  (let (pins key x y seen e a b segs nets)
    (setq segs 0)
    (setq nets 0)
    (setq seen nil)
    (setq pins (cdxPinList))
    (foreach p pins
      (setq key (car p))
      (setq e (assoc key seen))
      (if e
          (rplacd e (cons (list (cadr p) (caddr p)) (cdr e)))
          (setq seen (cons (list key (list (cadr p) (caddr p))) seen))
          )
      )
    (foreach e seen
      (setq a (cadr e))
      (setq b (caddr e))
      (when (and a b)
        (setq nets (1+ nets))
        (if (and (not (equal (car a) (car b))) (not (equal (cadr a) (cadr b))))
            (errset (axlDBCreateLine (list a (list (car b) (cadr a)) b) width layer) t)
            (errset (axlDBCreateLine (list a b) width layer) t)
            )
        (setq segs (1+ segs))
        )
      )
    (list 'nets nets 'segments segs 'pins (length pins))
    )
  )

(defun cdxRouteBoard ()
  (cdxRouteBoardEx nil "ETCH/TOP")
  )
