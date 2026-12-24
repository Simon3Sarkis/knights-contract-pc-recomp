#!/bin/bash
# Ends a build of ours that waits or runs, with everything it started:  tools/build_stop.sh <label>
# Ending only tools/build.sh or build_turn.py leaves pc.py alive, and that builds later on its own, beside the next one (2026-12-23).
powershell -NoProfile -Command "\$a = Get-CimInstance Win32_Process -Filter \"Name='python.exe'\" | ? { \$_.CommandLine -match '(build_turn|pc)\.py\"? .*--label $1 ' }; foreach (\$p in \$a) { taskkill /F /T /PID \$p.ProcessId }; Start-Sleep 1; \$n = @(Get-CimInstance Win32_Process -Filter \"Name='python.exe'\" | ? { \$_.CommandLine -match '--label $1 ' }).Count; \"left: \$n\"; exit \$n"
