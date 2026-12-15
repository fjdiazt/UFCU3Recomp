$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true  # PowerShell 7.4+
$d = (New-Item -ItemType Directory -Force out/test/plugins).FullName
clang++ -std=c++23 -Iinclude -shared tests/native/probe.cpp -o "$d/probe.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_AI tests/native/probe.cpp -o "$d/ai.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_BOTH tests/native/probe.cpp -o "$d/both.dll"
clang++ -std=c++23 -Iinclude -shared tests/native/ai_probe.cpp -o "$d/poll.dll"
foreach ($name in 'mod_api','ai_api','mod_fight') {
    clang++ -std=c++23 -Iinclude -Isrc "tests/native/$name.cpp" -o "$d/$name.exe"
}
& "$d/mod_api.exe" "$d/probe.dll"
& "$d/ai_api.exe" "$d/poll.dll"
& "$d/mod_fight.exe"
