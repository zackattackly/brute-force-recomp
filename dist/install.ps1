# Brute Force PC recomp - installer.
# Copies the loader to %LOCALAPPDATA%\BruteForceRecomp, finds your own copy of the game, sets up online play if you want it,
# and puts a "Brute Force" shortcut on the desktop. Nothing from the game itself is in this download: it runs your copy.
param([string]$Target = "$env:LOCALAPPDATA\BruteForceRecomp", [switch]$NoShortcut, [string]$GameFolder = "", [string]$Online = "", [switch]$Update)   # -Update: from update.ps1, no questions
$ErrorActionPreference = 'Stop'
$src = Join-Path $PSScriptRoot 'files'
function Stop-Here { if (-not $Update) { Read-Host "  Press Enter to close" | Out-Null }; exit 1 }
Write-Host ""
Write-Host "  Brute Force - PC recomp installer" -ForegroundColor Cyan
Write-Host "  ---------------------------------"
Write-Host ""

function Test-GameFolder([string]$p) { return $p -and (Test-Path (Join-Path $p 'default.xbe')) -and (Test-Path (Join-Path $p 'data\common.tgz')) }

# 1. the files
if (Get-Process bflaunch -ErrorAction SilentlyContinue) { Write-Host "  The game is running. Close it first, then run the installer again." -ForegroundColor Yellow; Stop-Here }
New-Item -ItemType Directory -Force $Target | Out-Null
# Helpers left running by an earlier version (its online helper could hang and outlive the game) keep their files locked:
# close them first, or the copy fails and the old program stays
foreach ($p in 'bflist', 'bfview', 'bfserver') { Get-Process $p -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($Target, [StringComparison]::OrdinalIgnoreCase) } | Stop-Process -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 500
try { Copy-Item (Join-Path $src '*') $Target -Recurse -Force -ErrorAction Stop }
catch { Write-Host "  Could not replace a file: $($_.Exception.Message)" -ForegroundColor Red; Write-Host "  Restart the PC and run the installer again." -ForegroundColor Yellow; Stop-Here }
Write-Host "  Installed to $Target"

# 2. the game (an extracted game folder: default.xbe and the data folder)
$game = $GameFolder
if (-not (Test-GameFolder $game)) {
    $old = Join-Path $Target 'gamepath.txt'
    if (Test-Path $old) { $g = (Get-Content $old -TotalCount 1).Trim(); if (Test-GameFolder $g) { $game = $g } }
}
if (-not (Test-GameFolder $game)) {
    Write-Host "  Looking for your Brute Force game folder..."
    $roots = @("$env:USERPROFILE\Desktop", "$env:USERPROFILE\OneDrive\Desktop", "$env:USERPROFILE\Downloads", "$env:USERPROFILE\Documents", "$env:USERPROFILE\Games", "C:\Games", "D:\", "E:\") | Where-Object { Test-Path $_ }
    foreach ($r in $roots) {
        $hit = Get-ChildItem $r -Filter default.xbe -Recurse -Depth 4 -ErrorAction SilentlyContinue | Where-Object { Test-GameFolder $_.DirectoryName } | Select-Object -First 1
        if ($hit) { $game = $hit.DirectoryName; break }
    }
    if ($game) { Write-Host "  Found: $game" }
}
if ($Update -and -not (Test-GameFolder $game)) { Write-Host "  The game folder was not found."; Stop-Here }
if (-not (Test-GameFolder $game)) {
    Write-Host "  Please pick your Brute Force game folder (the one with default.xbe in it)."
    Add-Type -AssemblyName System.Windows.Forms
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = "Pick your Brute Force game folder (it has default.xbe in it)"
    while ($true) {
        if ($dlg.ShowDialog() -ne 'OK') { Write-Host "  No game folder picked. Run the installer again when you have it." -ForegroundColor Yellow; Stop-Here }
        if (Test-GameFolder $dlg.SelectedPath) { $game = $dlg.SelectedPath; break }
        [System.Windows.Forms.MessageBox]::Show("That folder has no default.xbe and data\common.tgz. Pick the extracted Brute Force game folder.", "Brute Force") | Out-Null
    }
}
Set-Content (Join-Path $Target 'gamepath.txt') $game -Encoding ascii
Write-Host "  Game folder: $game"

# 2b. Dec 8: the co-op lobby's heroes and guns. They are made from the game's data, so this download has none: they are built once
#     from YOUR game folder, with the official portable Python from python.org (checked against its published SHA-256).
function Get-Python($py) {
    if (-not (Test-Path $py)) {
        $pz = Join-Path $env:TEMP 'bf-python-3.15.2-embed-amd64.zip'
        Write-Host "  Downloading portable Python 3.15.2 (13 MB) from python.org..."
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $pp = $ProgressPreference; $ProgressPreference = 'SilentlyContinue'
        Invoke-WebRequest -UseBasicParsing 'https://www.python.org/ftp/python/3.15.2/python-3.15.2-embed-amd64.zip' -OutFile $pz
        $ProgressPreference = $pp
        if ((Get-FileHash $pz -Algorithm SHA256).Hash -ne 'D012F3AA29CF07436DAE8AEA1FEC0FD195C2612A0B059B1F915AE0AFB9AD1F62') { Remove-Item $pz; throw 'the Python download was damaged (checksum differs)' }
        Expand-Archive $pz (Join-Path $Target 'python') -Force; Remove-Item $pz
    }
}
$lb = Join-Path $Target 'lobby'; $stamp = Join-Path $lb 'made_v1.txt'
if (-not (Test-Path $stamp)) {
    Write-Host "  Building the co-op lobby's heroes and guns from your game (once, about 2 minutes)..."
    $py = Join-Path $Target 'python\python.exe'
    try {
        Get-Python $py
        & $py -I (Join-Path $Target 'lobbytools\make_lobby.py') $game $lb
        if ($LASTEXITCODE -ne 0) { throw "the build stopped (code $LASTEXITCODE)" }
        Set-Content $stamp 'made from the game by lobbytools\make_lobby.py' -Encoding ascii
        Write-Host "  Lobby heroes and guns ready."
    } catch {
        Write-Host "  Could not build the lobby's heroes and guns: $($_.Exception.Message)" -ForegroundColor Yellow
        Write-Host "  The game works without them (the lobby shows no heroes). Run the installer again to retry." -ForegroundColor Yellow
    }
}


# 3. online play: PLAY ONLINE in the game's menu finds matches through the online server (server.txt holds its address)
$np = Join-Path $Target 'netplay.txt'
# Milestone 100: online play needs no setup. PLAY ONLINE goes through the online server's relay (server.txt), so nobody forwards
# ports. An old netplay.txt from the match-list version (list / upnp lines) is removed; other settings (password, offline) stay.
if (Test-Path $np) {
    $old = @(Get-Content $np | Where-Object { $_ -notmatch '^\s*(list|upnp|host)\b' -and $_.Trim() })
    if ($old.Count) { Set-Content $np $old -Encoding ascii } else { Remove-Item $np }
}
if ($Online -match '^[Nn]') { Set-Content $np 'offline' -Encoding ascii; Write-Host "  Online play off (netplay.txt says offline)." }
else { Write-Host "  Online play: on. Pick PLAY ONLINE in the game to host or join; no router setup needed." }
# 4. shortcuts
if (-not $NoShortcut) {
    $ws = New-Object -ComObject WScript.Shell
    foreach ($dir in @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs'))) {
        $lnk = $ws.CreateShortcut((Join-Path $dir 'Brute Force.lnk'))
        $lnk.TargetPath = Join-Path $Target 'play.bat'
        $lnk.WorkingDirectory = $Target
        $lnk.IconLocation = (Join-Path $Target 'bruteforce.ico') + ',0'
        $lnk.WindowStyle = 7
        $lnk.Description = 'Brute Force (PC recomp)'
        $lnk.Save()
    }
    Write-Host "  Shortcut 'Brute Force' added to the desktop and the Start menu."
}
Write-Host ""
Write-Host "  Done. The game starts full screen (F11 or Alt+Enter: window). Click in the game to use the mouse, F10 lets it go." -ForegroundColor Green
Write-Host ""
if (-not $NoShortcut) { if (-not $Update -and (Read-Host "  Start the game now? (Y/N)") -match '^[Yy]') { Start-Process (Join-Path $Target 'play.bat') -WorkingDirectory $Target -WindowStyle Minimized } }
