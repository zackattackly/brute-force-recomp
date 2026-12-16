# Builds the download: dist\files from the loader build, then BruteForceRecomp.zip (Install.bat, install.ps1, files\).
# Only the loader's own programs, the patches and the project's own assets go in; no game data (no xbox_hdd).
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot; $ld = Join-Path $here '..\loader'; $f = Join-Path $here 'files'
New-Item -ItemType Directory -Force $f | Out-Null
if (Test-Path (Join-Path $here 'server.txt')) { Copy-Item (Join-Path $here 'server.txt') $f -Force }   # the online server's address (set once by whoever runs the server)
foreach ($n in 'Start online server.bat','bfserver.exe','online_port.ps1') { $old = Join-Path $f $n; if (Test-Path $old) { Remove-Item $old -Force } }   # Milestone 100: the relay replaces them
Copy-Item (Join-Path $here 'update.ps1') $f -Force   # Dec 15: UPDATE NOW
foreach ($n in 'bflaunch.exe','bfcore.dll','bfview.exe','bflist.exe','bruteforce.ico','hitmarker.wav','hitmarker_img.raw') { Copy-Item (Join-Path $ld $n) $f -Force }
# Dec 1: a bfcore_new.dll (built while the game ran; the loader swaps it in at its next start) is the newest core: it goes in as bfcore.dll
$nc = Join-Path $ld 'bfcore_new.dll'; if ((Test-Path $nc) -and (Get-Item $nc).LastWriteTime -gt (Get-Item (Join-Path $ld 'bfcore.dll')).LastWriteTime) { Copy-Item $nc (Join-Path $f 'bfcore.dll') -Force }
# Dec 8: the co-op lobby. Its hero and gun models come from the game's data, so they are NOT in the download: the installer builds them
# from the player's own game (tools\make_lobby.py with the portable Python from python.org). Only the build scripts, the 319 names their
# code spells out (lobby_names.json) and our own hand measurements (lobby\sockets.bin) are copied. Never copy loader\lobby\char*.bin / weapons.bin.
$lt = Join-Path $f 'lobbytools'; New-Item -ItemType Directory -Force $lt | Out-Null
foreach ($n in 'make_lobby.py','lobby_names.json','xmb2xml.py','bxml.py','bxsd.py','bfhash.py','tex2png.py','char2gltf.py','mesh2obj.py','anim2json.py','anim2bvh.py','lobby_chars.py','lobby_weapons.py') { Copy-Item (Join-Path $here "..\tools\$n") $lt -Force }
New-Item -ItemType Directory -Force (Join-Path $f 'lobby') | Out-Null; Copy-Item (Join-Path $ld 'lobby\sockets.bin') (Join-Path $f 'lobby') -Force
Get-ChildItem (Join-Path $f 'lobby') | Where-Object { $_.Name -ne 'sockets.bin' } | Remove-Item -Force
New-Item -ItemType Directory -Force (Join-Path $f 'patches') | Out-Null
Copy-Item (Join-Path $ld 'patches\*.bfp') (Join-Path $f 'patches') -Force
$zip = Join-Path $here '..\BruteForceRecomp.zip'; if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path (Join-Path $here 'Install.bat'), (Join-Path $here 'install.ps1'), $f -DestinationPath $zip -CompressionLevel Optimal
Get-Item $zip | Select-Object FullName, @{n='MB'; e={[math]::Round($_.Length / 1MB, 1)}}
