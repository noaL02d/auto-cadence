bestsave on $\best.wir
status_file $\fanout.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1) (wire 1)
fanout 5
write routes $\fanout.rte
report status $\fanout_final.sts
