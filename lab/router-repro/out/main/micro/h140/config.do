bestsave on best.wir
status_file run.sts
unit mil
rule pcb (clearance 6 (type wire_wire))
rule pcb (width 6)
grid smart (via 1) (wire 1)
route 50
clean 2
write routes final.rte
report status final.sts
