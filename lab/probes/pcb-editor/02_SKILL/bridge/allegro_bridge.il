;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;; allegro_bridge.il — Allegro X 25.1 external control channel
;;
;; SKILL has no TCP API (only ipc* pipe functions), so the child process owns
;; the socket and we talk to it over stdin/stdout:
;;
;;   client --TCP 127.0.0.1:9030--> bridge_helper.py --stdout--> abDataHandler
;;                                        ^                          | evalstring
;;                                        +---- ipcWriteProcess -----+
;;
;; USAGE (Command window, one line each):
;;   skill load("D:/work_space/Research/Junchi Yan/cadence/pcb-editor/02_SKILL/bridge/allegro_bridge.il")
;;   skill abStart()
;;
;; Then from outside:
;;   python bridge_client.py "axlVersionIdGet()"
;;
;; Stop with abStop(); check with abStatus(); smoke-test with abSelfTest().
;;
;; Derived from the MIT-licensed Cadence-MCP-SPB17 bridge (17.4), adapted to
;; hard-code this test rig's paths and re-verified on 25.1.
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

abChild  = nil
abBuf    = ""
abPort   = 9030
;; ipcBeginProcess splits the command line on spaces, so the runtime copy must
;; live somewhere without spaces (this volume has 8.3 names disabled).
abPython = "D:/software/Python/Python314/python.exe"
abRoot   = or( getShellEnvVar("CDX_BRIDGE_DIR") "D:/cdx_bridge" )

procedure( abHelperPath()
    strcat(abRoot "/bridge_helper.py")
)

procedure( abLogPath()
    strcat(abRoot "/bridge_skill.log")
)

;; Collapse any value to a single line: an embedded newline desyncs the stream.
procedure( abFlatten( v )
    let( (s)
        s = if( stringp(v) v sprintf(nil "%L" v) )
        buildString(parseString(s "\n") " ")
    )
)

procedure( abTrim( s )
    let( (r)
        r = if( s s "" )
        while( r && (strlen(r) > 0) &&
               member(substring(r strlen(r) 1) list(" " "\t" "\r"))
            r = substring(r 1 (strlen(r) - 1))
        )
        r
    )
)

;; Evaluate one expression; never let an error escape the IPC callback.
procedure( abEval( line )
    let( (r)
        r = errset( evalstring(line) )
        if( r
            sprintf(nil "%L" car(r))
            sprintf(nil "ERROR %s" abFlatten(errset.errset))
        )
    )
)

procedure( abSafeEval( line )
    let( (r)
        r = errset(abEval(line))
        if( r car(r) "ERROR internal failure in abEval" )
    )
)

;; Data arrives in arbitrary chunks; buffer and only evaluate complete lines.
procedure( abDataHandler( cid data )
    let( (nl idx line)
        abBuf = strcat( if(abBuf abBuf "") data )
        nl = "\n"
        while( (idx = index(abBuf nl))
            line = substring(abBuf 1 (strlen(abBuf) - strlen(idx)))
            abBuf = substring(idx 2)
            unless( abBuf abBuf = "" )
            line = abTrim(line)
            when( line && nequal(line "")
                ipcWriteProcess(cid strcat(abSafeEval(line) nl))
            )
        )
        t
    )
)

procedure( abErrHandler( cid data )
    printf("allegroBridge[helper stderr]: %s\n" data)
    t
)

procedure( abPostFunc( cid )
    printf("allegroBridge: helper process exited\n")
    abChild = nil
    t
)

procedure( abStart( @optional (port nil) )
    when( port abPort = port )
    if( abChild
        then
            printf("allegroBridge: already running (child %L)\n" abChild)
            abChild
        else
            let( (cmd helper)
                helper = abHelperPath()
                cond(
                    ( !isFile(helper)
                        printf("allegroBridge: helper not found at %s\n" helper)
                        nil )
                    ( t
                        cmd = sprintf(nil "%s %s %d" abPython helper abPort)
                        printf("allegroBridge: starting: %s\n" cmd)
                        abBuf = ""
                        abChild = ipcBeginProcess(cmd "" 'abDataHandler 'abErrHandler 'abPostFunc abLogPath())
                        if( abChild
                            then printf("allegroBridge: LISTENING on 127.0.0.1:%d (child %L)\n" abPort abChild)
                            else printf("allegroBridge: FAILED to start helper\n")
                        )
                        abChild )
                )
            )
    )
)

procedure( abStop()
    if( abChild
        then
            errset( ipcKillProcess(abChild) )
            abChild = nil
            printf("allegroBridge: stopped\n")
            t
        else
            printf("allegroBridge: not running\n")
            nil
    )
)

procedure( abStatus()
    printf("allegroBridge: child=%L port=%d alive=%L\n"
           abChild abPort (if abChild ipcIsAliveProcess(abChild) nil))
    t
)

procedure( abSelfTest()
    printf("abEval str -> %s\n" abSafeEval("strcat(\"hello \" \"world\")"))
    printf("abEval num -> %s\n" abSafeEval("1+2"))
    t
)

printf("\n=== allegroBridge.il loaded (25.1) ===\n")
printf("  abStart()  start helper + socket on 127.0.0.1:%d\n" abPort)
printf("  abStatus() abStop() abSelfTest()\n")
