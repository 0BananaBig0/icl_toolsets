# Run in a disposable directory. CASE and FIXTURE select the maintained inputs.
if {[catch {
    set fixture $::env(FIXTURE)
    set case $::env(CASE)
    set_context patterns -ijtag
    if {$case in {singleA singleB}} {
        set lane [string index $case end]
        set top Chip$lane
        read_icl $fixture/leaf.icl -force
        read_icl $fixture/$top.icl -force -bsdl_file $fixture/Probe$lane.bsdl
    } else {
        set top Board
        read_icl $fixture/singleA/complete.icl -force
        if {$case ne "boardA"} {read_icl $fixture/singleB/complete.icl -force}
        read_icl $fixture/$case/board.icl -force
    }
    set_current_design $top
    if {$top ne "Board"} {write_icl complete.icl -modules $top -hierarchical -replace}
    set_system_mode analysis
    open_pattern_set test -no_initial_ireset
    if {[info exists ::env(REPLAY)]} {
        dofile $::env(REPLAY)
    } else {
        iReset
        if {$top eq "Board"} {
            iWrite cA.a.value 5
            iApply
            if {$case ne "boardA"} {
                iWrite cB.a.value 5
                iApply
            }
        } else {
            iWrite a.value 5
            iApply
        }
    }
    close_pattern_set
    write_patterns result.pdl -pdl -pattern_sets test
} message]} {
    puts stderr "PROBE_ERROR $message"
    exit -force 1
}
exit -force 0
