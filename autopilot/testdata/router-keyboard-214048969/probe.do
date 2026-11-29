# SPECCTRA PCB Tutorial for release 8.0
# basic.do
#
# NOTE: $ Notation represents the design file directory path
#
bestsave on $\best.wir
status_file $\route.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
smart_route
write routes $\final.rte
report status $\final.sts
