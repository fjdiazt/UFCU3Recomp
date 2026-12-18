$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true  # PowerShell 7.4+
$d = (New-Item -ItemType Directory -Force out/test/plugins).FullName
clang++ -std=c++23 -Iinclude -shared tests/native/probe.cpp -o "$d/probe.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_AI tests/native/probe.cpp -o "$d/ai.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_BOTH tests/native/probe.cpp -o "$d/both.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_V2 tests/native/ai_probe.cpp -o "$d/axes.dll"
clang++ -std=c++23 -Iinclude -shared tests/native/ai_probe.cpp -o "$d/poll.dll"
clang++ -std=c++23 -Iinclude -shared -DPROBE_SETTINGS tests/native/probe.cpp -o "$d/settings.dll"
if ($env:UFC3_SDK) {
    clang++ -std=c++23 -Isrc -isystem "$env:UFC3_SDK/include" tests/native/settings_file.cpp -o "$d/settings_file.exe"
    & "$d/settings_file.exe"
}
foreach ($name in 'mod_reads','mod_api','ai_api','mod_fight','foot_rig','foot_draw') {
    clang++ -std=c++23 -Iinclude -Isrc "tests/native/$name.cpp" -o "$d/$name.exe"
}
& "$d/mod_reads.exe"
& "$d/mod_api.exe" "$d/probe.dll"
& "$d/ai_api.exe" "$d/poll.dll"
& "$d/ai_api.exe" "$d/axes.dll"
& "$d/mod_fight.exe"
& "$d/foot_rig.exe"
& "$d/foot_draw.exe"
clang++ -std=c++23 -Iinclude -shared tests/native/foot_probe.cpp -o "$d/foot.dll"
Copy-Item "$d/foot.dll" "$d/foot2.dll" -Force
clang++ -std=c++23 -Iinclude -Isrc tests/native/foot_api.cpp -o "$d/foot_api.exe"
& "$d/foot_api.exe" "$d/foot.dll" "$d/foot2.dll" "$d/probe.dll" "$d/poll.dll"
