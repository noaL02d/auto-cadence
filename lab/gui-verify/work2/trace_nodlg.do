select_product Allegro PCB Router 6U with ADV and DFM Option and HP Option
bestsave on best.wir
status_file run.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1) (wire 1)
fanout 5
route 25
clean 2
route 50 16
clean 4
write routes final.rte
report status final.sts
quit -c
