# One-shot staged autoroute, used to observe the router's call order.
# Same skeleton as share/specctra/tutorial/alternat.do.
bestsave on $\best.wir
status_file $\trace_monitor.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1) (wire 1)
fanout 5
route 25
clean 2
route 50 16
clean 4
write routes $\trace_final.rte
report status $\trace_final.sts
