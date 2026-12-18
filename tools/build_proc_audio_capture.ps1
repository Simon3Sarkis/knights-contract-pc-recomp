# Build tools\proc_audio_capture.exe into work\bin (needs devenv.bat's Clang + VS Build Tools).
$root = Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force (Join-Path $root 'work\bin') | Out-Null
cmd /c "`"$(Join-Path $root 'devenv.bat')`" clang++ -O2 -std=c++20 -DUNICODE -D_UNICODE `"$(Join-Path $PSScriptRoot 'proc_audio_capture.cpp')`" -o `"$(Join-Path $root 'work\bin\proc_audio_capture.exe')`" -lole32 -lmmdevapi -luuid"
