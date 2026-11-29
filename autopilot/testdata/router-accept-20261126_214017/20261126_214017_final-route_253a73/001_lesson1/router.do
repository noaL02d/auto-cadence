bestsave on best.wir
status_file router_status.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1) (wire 1)
bus diagonal
fanout 5
route 25
clean 2
write routes final.rte
report status final.sts
