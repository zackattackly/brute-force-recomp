# Brute Force PC recomp - updater (Dec 15). play.bat starts it after UPDATE NOW was pressed in the game's menus.
# Downloads the newest BruteForceRecomp.zip from this project's GitHub releases, checks it against the SHA-256 that GitHub lists for it,
# installs it over this folder with its own install.ps1 -Update (settings, saves and the game folder stay) and starts the game again.
# If anything goes wrong, the version that was here is put back and started. Log: update_log.txt
param([string]$Zip = "", [switch]$NoStart)   # -Zip <file>, -NoStart: for testing
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot; $log = Join-Path $here 'update_log.txt'; $work = Join-Path $env:TEMP ("BruteForceUpdate_" + $PID)
$api = 'https://api.github.com/repos/zackattackly/brute-force-recomp/releases/latest'
Set-Content $log "update started $(Get-Date -Format s)" -Encoding utf8
function Log([string]$t) { Add-Content $log $t -Encoding utf8 }

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$form = New-Object System.Windows.Forms.Form
$form.Text = 'Brute Force - update'; $form.ClientSize = New-Object System.Drawing.Size(420, 104); $form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'; $form.MaximizeBox = $false; $form.MinimizeBox = $false; $form.ControlBox = $false; $form.TopMost = $true
try { $form.Icon = New-Object System.Drawing.Icon (Join-Path $here 'bruteforce.ico') } catch { }
$label = New-Object System.Windows.Forms.Label; $label.SetBounds(16, 16, 388, 24); $label.Font = New-Object System.Drawing.Font('Segoe UI', 10); $form.Controls.Add($label)
$bar = New-Object System.Windows.Forms.ProgressBar; $bar.SetBounds(16, 52, 388, 26); $bar.Maximum = 100; $form.Controls.Add($bar)
function Show-Step([string]$t, [int]$p = -1) { $label.Text = $t; if ($p -ge 0) { $bar.Value = [math]::Min(100, $p) }; [System.Windows.Forms.Application]::DoEvents() }
$form.Show()

function Get-Download([string]$url, [string]$to, [long]$size) {
    $rq = [Net.HttpWebRequest]::Create($url); $rq.UserAgent = 'BruteForceRecomp'; $rq.Timeout = 20000; $rq.ReadWriteTimeout = 30000
    $rs = $rq.GetResponse(); $in = $rs.GetResponseStream(); $out = [IO.File]::Create($to)
    try { $b = New-Object byte[] 131072; $t = [long]0
        while (($n = $in.Read($b, 0, $b.Length)) -gt 0) { $out.Write($b, 0, $n); $t += $n; Show-Step ("Downloading the update...  {0:N1} of {1:N1} MB" -f ($t / 1MB), ($size / 1MB)) ([int](90 * $t / [math]::Max(1, $size))) } }
    finally { $out.Close(); $in.Close(); $rs.Close() } }

$ok = $false; $saved = @(); $backup = Join-Path $work 'before'
try {
    # 1. the game must be closed (it is closing: play.bat starts this after it)
    Show-Step 'Closing the game...' 0
    for ($i = 0; $i -lt 60; $i++) {
        $run = @(Get-Process bflaunch, bfview, bflist -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($here + '\', [StringComparison]::OrdinalIgnoreCase) })
        if (-not $run.Count) { break }
        if ($i -eq 30) { $run | Stop-Process -Force -ErrorAction SilentlyContinue }
        Start-Sleep -Milliseconds 500; [System.Windows.Forms.Application]::DoEvents() }
    New-Item -ItemType Directory -Force $work | Out-Null
    # 2. the download
    if (-not $Zip) {
        Show-Step 'Looking for the newest version...' 0
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $rel = Invoke-RestMethod -UseBasicParsing $api -UserAgent 'BruteForceRecomp' -TimeoutSec 20
        $as = $rel.assets | Where-Object { $_.name -eq 'BruteForceRecomp.zip' } | Select-Object -First 1
        if (-not $as) { throw 'the newest release has no BruteForceRecomp.zip' }
        if ($as.digest -notmatch '^sha256:([0-9a-fA-F]{64})$') { throw 'the release lists no checksum' }
        $want = $Matches[1]; Log "$($rel.tag_name), $($as.size) bytes"
        $Zip = Join-Path $work 'BruteForceRecomp.zip'; Get-Download $as.browser_download_url $Zip $as.size
        if ((Get-Item $Zip).Length -ne $as.size) { throw 'the download is not complete' }
        if ((Get-FileHash $Zip -Algorithm SHA256).Hash -ne $want) { throw 'the download is damaged (checksum differs)' }
        Log 'downloaded, checksum right'
    }
    Show-Step 'Unpacking...' 91
    $new = Join-Path $work 'new'; Expand-Archive $Zip $new -Force
    $inst = Join-Path $new 'install.ps1'; $src = Join-Path $new 'files'
    if (-not (Test-Path $inst) -or -not (Test-Path (Join-Path $src 'bflaunch.exe')) -or -not (Test-Path (Join-Path $src 'bfcore.dll'))) { throw 'the download does not have the expected files' }
    # 3. what is here now is kept until the new version is in
    Show-Step 'Keeping a copy of the version you have...' 93
    foreach ($f in Get-ChildItem $src -Recurse -File) { $r = $f.FullName.Substring($src.Length + 1); $o = Join-Path $here $r
        if (Test-Path $o) { $d = Join-Path $backup $r; New-Item -ItemType Directory -Force (Split-Path $d) | Out-Null; Copy-Item $o $d; $saved += $r } }
    # 4. the new version's own installer
    Show-Step 'Installing...' 95
    $p = Start-Process powershell -ArgumentList "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$inst`" -Target `"$here`" -NoShortcut -Update" -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $work 'install.txt')
    $null = $p.Handle; while (-not $p.HasExited) { Start-Sleep -Milliseconds 100; [System.Windows.Forms.Application]::DoEvents() }
    Log (Get-Content (Join-Path $work 'install.txt') -Raw)
    if ($p.ExitCode -ne 0) { throw "the installer stopped (code $($p.ExitCode))" }
    $ok = $true; Log 'installed'; Show-Step 'Done. Starting the game...' 100; Start-Sleep -Milliseconds 700
} catch {
    $why = $_.Exception.Message; Log "FAILED: $why"
    foreach ($r in $saved) { try { Copy-Item (Join-Path $backup $r) (Join-Path $here $r) -Force } catch { Log "could not put back $r" } }
    $form.Hide()
    [System.Windows.Forms.MessageBox]::Show("The update did not work: $why.`n`nYour version is unchanged and starts now. You can try again later, or download BruteForceRecomp.zip yourself.", 'Brute Force - update') | Out-Null
}
$form.Close()
try { if (Test-Path $work) { Remove-Item $work -Recurse -Force } } catch { }
if (-not $NoStart) { Start-Process (Join-Path $here 'play.bat') -WorkingDirectory $here -WindowStyle Minimized }
if (-not $ok) { exit 1 }
