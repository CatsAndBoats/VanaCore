# Starts several PlayOnlines the way VanaCore App's AUTO START does (app\dll\home_autostart.cpp), without logging in, and
# says which came up and stayed up. For a report of a profile that AUTO START "skipped": one PlayOnline of several that
# never showed a window, with no crash log.
#
#   powershell -ExecutionPolicy Bypass -File tools\polstart\polstart.ps1                 six, 2 s apart, watched 20 s
#   ... -Count 8 -Gap 1 -Watch 30                                                        more, closer, watched longer
#   ... -Close                                                                           closes them again after the report
#
# Each one is VanaCore.exe --retail --ini <a copy of vanacore.ini with [client] retail.slot=0>, so PlayOnline stops at its
# member list and nothing logs in. The copies are in %TEMP%\VanaCore\polstart-<n>\, not in VanaCore's folder. The next is
# started -Gap seconds after the one before has its pol.exe running (or its VanaCore.exe has ended), as the App does it.
# Run it from a PowerShell that is NOT elevated, as the App is: VanaCore.exe then asks Windows for administrator rights
# itself, once for each.
#
# Through the App itself, with its own AUTO START button:
#
#   ... -App                 with VanaCore App closed. Adds -Count profiles "Test 1".. to the App's vanacore.ini, each with
#                            no PlayOnline slot (no login) and Auto Start on, and takes Auto Start off your own profiles
#                            meanwhile; then waits for you to open the App and press AUTO START, watches the PlayOnlines
#                            that come up, reports as above (by profile, from logs\vanacore.log), and once they and the App
#                            are closed puts your profiles back as they were.
#   ... -SetupOnly           only adds the test profiles;   ... -Restore   only puts yours back (the App closed for both)
#
# The test profiles' files are vanacore.profile-test<n>.ini in VanaCore's folder (the App takes a profile's file from
# there only), copies of vanacore.ini; vanacore.ini as it was is kept beside it as vanacore.ini.before-polstart.
param(
    [int]$Count = 6,
    [int]$Gap = 2,
    [int]$Watch = 20,
    [string]$Dir = (Join-Path $PSScriptRoot '..\..\app\build\Release'),
    [string]$Ini = '',
    [switch]$Close,
    [switch]$App,
    [switch]$SetupOnly,
    [switch]$Restore
)

$ErrorActionPreference = 'Stop'
$Dir = (Resolve-Path $Dir).Path
$exe = Join-Path $Dir 'VanaCore.exe'
$viaApp = $App -or $SetupOnly -or $Restore
if (-not $viaApp -and (-not (Test-Path $exe) -or -not (Test-Path (Join-Path $Dir 'VanaCore.Core.dll')))) {
    Write-Host "VanaCore.exe and VanaCore.Core.dll aren't both in $Dir (-Dir names VanaCore's folder)." -ForegroundColor Red
    exit 2
}
if ($Ini -eq '') { $Ini = Join-Path $Dir 'vanacore.ini' }

Add-Type -Namespace PolStart -Name Native -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern bool WritePrivateProfileStringW(string section, string key, string value, string file);
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern uint GetPrivateProfileStringW(string section, string key, string fallback, char[] text, uint size, string file);
'@

function Get-PolIds {
    @(Get-Process -Name pol -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
}

# --- through the App: its own AUTO START, with test profiles -----------------------------------------------------------

function Get-IniKeys([string]$file, [string]$section) {
    $text = New-Object char[] 32768
    $n = [PolStart.Native]::GetPrivateProfileStringW($section, [NullString]::Value, '', $text, 32768, $file)
    @((New-Object string ($text, 0, [int]$n)).Split([char]0) | Where-Object { $_ -ne '' })
}

function Get-IniValue([string]$file, [string]$section, [string]$key) {
    $text = New-Object char[] 4096
    $n = [PolStart.Native]::GetPrivateProfileStringW($section, $key, '', $text, 4096, $file)
    (New-Object string ($text, 0, [int]$n)).Trim()
}

# ($value $null: the key taken out)
function Set-IniValue([string]$file, [string]$section, [string]$key, $value) {
    if ($null -eq $value) { $value = [NullString]::Value }
    if (-not [PolStart.Native]::WritePrivateProfileStringW($section, $key, $value, $file)) {
        throw "couldn't write [$section] $key to $file"
    }
}

$appIni = Join-Path $Dir 'vanacore.ini'
$state = Join-Path $env:TEMP 'VanaCore\polstart-app.json'
$testFile = '^vanacore\.profile-test\d+\.ini$'

function Test-AppClosed {
    if (@(Get-Process -Name VanaCoreApp -ErrorAction SilentlyContinue).Count -gt 0) {
        Write-Host 'VanaCore App is open: close it first (it keeps the profiles in memory and writes them back).' -ForegroundColor Red
        exit 2
    }
}

# Your profiles as they were: the test profiles out of [app.profiles], [app.autostart] and [app] profile as kept, the
# test profiles' files gone
function Restore-App {
    if (-not (Test-Path $state)) {
        Write-Host 'Nothing to put back: no test profiles were added from here.'
        return
    }
    $kept = Get-Content $state -Raw | ConvertFrom-Json
    $ini = $kept.Ini
    foreach ($key in (Get-IniKeys $ini 'app.profiles')) {
        $value = Get-IniValue $ini 'app.profiles' $key
        if ($value.Substring($value.LastIndexOf('|') + 1).Trim() -match $testFile) { Set-IniValue $ini 'app.profiles' $key $null }
    }
    foreach ($key in (Get-IniKeys $ini 'app.autostart')) { Set-IniValue $ini 'app.autostart' $key $null }
    $i = 0
    foreach ($file in @($kept.Autos)) { Set-IniValue $ini 'app.autostart' "$i" $file; $i++ }
    if ($kept.Profile -ne '') { Set-IniValue $ini 'app' 'profile' $kept.Profile }
    foreach ($file in @($kept.Files)) { Remove-Item (Join-Path (Split-Path $ini) $file) -Force -ErrorAction SilentlyContinue }
    Remove-Item $state -Force
    Write-Host "Your profiles are back as they were ($($kept.Autos.Count) with Auto Start on); the test profiles are gone."
}

function Add-TestProfiles {
    if (-not (Test-Path $appIni)) {
        Write-Host "$appIni isn't there (-Dir names VanaCore's folder, where VanaCore App keeps its profiles)." -ForegroundColor Red
        exit 2
    }
    if (Test-Path $state) { Restore-App }
    Copy-Item $appIni "$appIni.before-polstart" -Force
    $autos = @(Get-IniKeys $appIni 'app.autostart' | ForEach-Object { Get-IniValue $appIni 'app.autostart' $_ })
    $next = 0
    foreach ($key in (Get-IniKeys $appIni 'app.profiles')) {
        $number = 0
        if ([int]::TryParse($key, [ref]$number) -and $number -ge $next) { $next = $number + 1 }
    }
    $made = @()
    foreach ($n in 1..$Count) {
        $file = "vanacore.profile-test$n.ini"
        $path = Join-Path $Dir $file
        Copy-Item $appIni $path -Force
        Set-IniValue $path 'client' 'retail.slot' '0'
        Set-IniValue $appIni 'app.profiles' "$($next + $n - 1)" "Test $n|$file"
        $made += $file
    }
    # (kept before [app.autostart] changes, so a stop half way can still be put back)
    @{ Ini = $appIni; Autos = $autos; Files = $made; Profile = (Get-IniValue $appIni 'app' 'profile') } | ConvertTo-Json | Set-Content $state -Encoding UTF8
    foreach ($key in (Get-IniKeys $appIni 'app.autostart')) { Set-IniValue $appIni 'app.autostart' $key $null }
    foreach ($n in 1..$Count) { Set-IniValue $appIni 'app.autostart' "$($n - 1)" $made[$n - 1] }
    Write-Host "Added $Count test profiles (Test 1 to Test $Count) with no PlayOnline slot and Auto Start on; Auto Start is off for your own $($autos.Count) meanwhile."
}

# The new part of logs\vanacore.log since `from` (its length then), as lines
function Read-LogSince([string]$log, [long]$from) {
    if (-not (Test-Path $log)) { return @() }
    $stream = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try {
        if ($stream.Length -lt $from) { $from = 0 } # (a new log since)
        $null = $stream.Seek($from, 'Begin')
        $reader = New-Object IO.StreamReader ($stream, [Text.Encoding]::UTF8)
        return @($reader.ReadToEnd() -split "`r?`n")
    } finally {
        $stream.Dispose()
    }
}

function Watch-App {
    $log = Join-Path $Dir 'logs\vanacore.log'
    $logAt = 0
    if (Test-Path $log) { $logAt = (Get-Item $log).Length }
    $before = Get-PolIds
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $seen = @()
    $last = -1
    Write-Host ''
    Write-Host 'Open VanaCore App, pick Retail and press AUTO START. Waiting for the PlayOnlines...' -ForegroundColor Cyan
    while ($true) {
        Start-Sleep -Milliseconds 250
        $ids = Get-PolIds
        foreach ($id in $ids) {
            if ($before -contains $id -or @($seen | Where-Object { $_.Pol -eq $id }).Count -gt 0) { continue }
            if ($last -lt 0) { $clock.Restart() }
            $last = $clock.ElapsedMilliseconds
            $seen += [pscustomobject]@{ Pol = $id; Up = $last; Gone = -1 }
            Write-Host ("  pol.exe {0} up at {1:n1} s" -f $id, ($last / 1000))
        }
        foreach ($one in $seen) {
            if ($one.Gone -lt 0 -and $ids -notcontains $one.Pol) {
                $one.Gone = $clock.ElapsedMilliseconds
                Write-Host ("  pol.exe {0} has gone, {1:n1} s after it came up" -f $one.Pol, (($one.Gone - $one.Up) / 1000)) -ForegroundColor Red
            }
        }
        if ($last -ge 0 -and $clock.ElapsedMilliseconds - $last -ge $Watch * 1000) { break } # (none new for -Watch seconds)
        if ($last -lt 0 -and $clock.ElapsedMilliseconds -ge 900000) {
            Write-Host 'No PlayOnline came up in 15 minutes.' -ForegroundColor Red
            break
        }
    }

    # which profile each was: VanaCore.exe's lines name its settings file and the game process it started
    $fileOf = @{}; $polOf = @{}; $lines = Read-LogSince $log $logAt
    foreach ($line in $lines) {
        if ($line -match '\[(\d+)\] \[VanaCore\.exe\] settings: .*(vanacore\.profile-test(\d+)\.ini) \(--ini\)') { $fileOf[$Matches[1]] = [int]$Matches[3] }
        elseif ($line -match '\[(\d+)\] \[VanaCore\.exe\] game process (\d+) started') { $polOf[$Matches[1]] = [int]$Matches[2] }
    }
    $failed = 0
    Write-Host ''
    if ($fileOf.Count -eq 0) {
        Write-Host "logs\vanacore.log doesn't say which profile each was ([logging] enabled=0?): by pol.exe only." -ForegroundColor Yellow
        foreach ($one in $seen) {
            $ok = $one.Gone -lt 0
            Write-Host ("pol.exe {0,-6} {1}" -f $one.Pol, $(if ($ok) { 'running' } else { 'gone {0:n1} s after it came up' -f (($one.Gone - $one.Up) / 1000) })) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
        }
        $failed = $Count - @($seen | Where-Object { $_.Gone -lt 0 }).Count
    } else {
        foreach ($n in 1..$Count) {
            $launchers = @($fileOf.Keys | Where-Object { $fileOf[$_] -eq $n })
            $pols = @($launchers | Where-Object { $polOf.ContainsKey($_) } | ForEach-Object { $polOf[$_] })
            $ok = $false
            if ($launchers.Count -eq 0) {
                $text = 'the App never started a VanaCore.exe for it'
            } elseif ($pols.Count -eq 0) {
                $text = 'VanaCore.exe started, but no PlayOnline'
            } else {
                $text = ''
                foreach ($pol in $pols) {
                    $one = @($seen | Where-Object { $_.Pol -eq $pol })
                    $process = Get-Process -Id $pol -ErrorAction SilentlyContinue
                    if ($one.Count -eq 0 -and $null -eq $process) { $part = "pol.exe $pol came and went before it was seen" }
                    elseif ($null -eq $process) { $part = ('pol.exe {0} gone {1:n1} s after it came up' -f $pol, (($one[0].Gone - $one[0].Up) / 1000)) }
                    elseif ($process.MainWindowHandle -eq 0) { $part = "pol.exe $pol running, but no window" }
                    else { $part = "pol.exe $pol running, window `"$($process.MainWindowTitle)`""; $ok = $true }
                    $text += $(if ($text -ne '') { '; ' } else { '' }) + $part
                }
                if ($pols.Count -gt 1) { $text += ' (started twice)' }
            }
            if (-not $ok) { $failed++ }
            Write-Host ("Test {0}  {1}" -f $n, $text) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
            if (-not $ok) {
                foreach ($id in @($launchers) + @($pols)) {
                    $own = @($lines | Where-Object { $_.Contains("[$id]") } | Select-Object -Last 6)
                    if ($own.Count -gt 0) { Write-Host "    logs\vanacore.log, process ${id}:" -ForegroundColor DarkGray }
                    foreach ($line in $own) {
                        if ($line.Length -gt 200) { $line = $line.Substring(0, 200) }
                        Write-Host "      $line" -ForegroundColor DarkGray
                    }
                }
            }
        }
    }
    Write-Host ''
    if ($failed -eq 0) {
        Write-Host "All $Count PlayOnlines are running with a window." -ForegroundColor Green
    } else {
        Write-Host "$failed of $Count didn't start or didn't stay." -ForegroundColor Red
    }

    # your profiles back, once nothing is using the test profiles' files
    if ($Close) {
        foreach ($one in $seen) { try { Stop-Process -Id $one.Pol -Force -ErrorAction Stop } catch { } }
    }
    Write-Host 'Close the PlayOnlines (and VanaCore App, if it is still open): your profiles go back once they are closed.' -ForegroundColor Cyan
    while ($true) {
        $ids = Get-PolIds
        $open = @($seen | Where-Object { $ids -contains $_.Pol }).Count + @(Get-Process -Name VanaCoreApp -ErrorAction SilentlyContinue).Count
        if ($open -eq 0) { break }
        Start-Sleep -Seconds 1
    }
    Restore-App
    return $failed
}

if ($viaApp) {
    Test-AppClosed
    if ($Restore) {
        Restore-App
        exit 0
    }
    Add-TestProfiles
    if ($SetupOnly) {
        Write-Host 'Open VanaCore App to see them. Put yours back with -Restore, the App and the PlayOnlines closed.'
        exit 0
    }
    $failed = Watch-App
    if ($failed -gt 0) { exit 1 }
    exit 0
}

# --- without the App: VanaCore.exe started from here, as the App starts it ---------------------------------------------

# The settings files: copies with the login off
$folder = Join-Path $env:TEMP ("VanaCore\polstart-" + $PID)
New-Item -ItemType Directory -Force $folder | Out-Null
$files = @()
foreach ($n in 1..$Count) {
    $file = Join-Path $folder "polstart-$n.ini"
    if (Test-Path $Ini) {
        Copy-Item $Ini $file -Force
    } else {
        [IO.File]::WriteAllText($file, "[client]`r`n", [Text.Encoding]::Unicode) # (UTF-16, as VanaCore writes it)
    }
    [PolStart.Native]::WritePrivateProfileStringW('client', 'retail.slot', '0', $file) | Out-Null
    $files += $file
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$elevated = (New-Object Security.Principal.WindowsPrincipal $identity).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$already = Get-PolIds
Write-Host "VanaCore:  $Dir"
Write-Host "Settings:  copies of $Ini in $folder ([client] retail.slot=0)"
Write-Host ("Starting $Count PlayOnlines, $Gap s apart" + $(if ($elevated) { ' (this PowerShell is elevated: the App is not)' } else { '' }) +
            $(if ($already.Count -gt 0) { "; $($already.Count) pol.exe running already, left alone" } else { '' }))

$clock = [Diagnostics.Stopwatch]::StartNew()
$runs = @()

# Each PlayOnline up so far: gone now?
function Update-Runs {
    $ids = Get-PolIds
    foreach ($run in $runs) {
        if ($run.Pol -ne 0 -and $run.Gone -lt 0 -and $ids -notcontains $run.Pol) {
            $run.Gone = $clock.ElapsedMilliseconds
            Write-Host ("  #{0}: its pol.exe {1} has gone, {2:n1} s after it came up" -f $run.N, $run.Pol, (($run.Gone - $run.Up) / 1000)) -ForegroundColor Red
        }
    }
}

foreach ($n in 1..$Count) {
    $before = Get-PolIds
    $started = $clock.ElapsedMilliseconds
    $process = Start-Process -FilePath $exe -ArgumentList ('--retail --ini "' + $files[$n - 1] + '"') -WorkingDirectory $Dir -PassThru
    $null = $process.Handle # (kept, or its exit code can't be read later)
    $run = [pscustomobject]@{ N = $n; Launcher = $process.Id; Exit = $null; Pol = 0; Started = $started; Up = -1; Gone = -1; Note = '' }
    $runs += $run
    while ($true) {
        $new = @(Get-PolIds | Where-Object { $before -notcontains $_ })
        if ($new.Count -eq 0 -and $process.HasExited) {
            $new = @(Get-PolIds | Where-Object { $before -notcontains $_ }) # (it came up just as VanaCore.exe ended)
        }
        if ($new.Count -gt 0) {
            $run.Pol = $new[0]
            $run.Up = $clock.ElapsedMilliseconds
            break
        }
        if ($process.HasExited) {
            $run.Exit = $process.ExitCode
            if ($run.Exit -eq 0) { $run.Note = 'its pol.exe came and went before it was seen' } else { $run.Note = "VanaCore.exe stopped, exit code $($run.Exit)" }
            break
        }
        if ($clock.ElapsedMilliseconds - $started -ge 180000) {
            $run.Note = 'no pol.exe after 3 minutes'
            break
        }
        Start-Sleep -Milliseconds 250
        Update-Runs
    }
    if ($run.Pol -ne 0) {
        Write-Host ("  #{0}: pol.exe {1} up after {2:n1} s" -f $n, $run.Pol, (($run.Up - $started) / 1000))
    } else {
        Write-Host ("  #{0}: {1}" -f $n, $run.Note) -ForegroundColor Red
    }
    $until = $clock.ElapsedMilliseconds + $Gap * 1000
    while ($n -lt $Count -and $clock.ElapsedMilliseconds -lt $until) {
        Start-Sleep -Milliseconds 250
        Update-Runs
    }
}

Write-Host "Watching them for $Watch s..."
$until = $clock.ElapsedMilliseconds + $Watch * 1000
while ($clock.ElapsedMilliseconds -lt $until) {
    Start-Sleep -Milliseconds 250
    Update-Runs
}

# The report: each one's pol.exe, whether it has a window, and for one that didn't stay what the log last said of it
$log = Join-Path $Dir 'logs\vanacore.log'
$failed = 0
Write-Host ''
foreach ($run in $runs) {
    $window = $false
    $title = ''
    if ($run.Pol -ne 0 -and $run.Gone -lt 0) {
        $p = Get-Process -Id $run.Pol -ErrorAction SilentlyContinue
        if ($p -ne $null) { $window = $p.MainWindowHandle -ne 0; $title = $p.MainWindowTitle }
    }
    if ($run.Pol -eq 0) {
        $state = $run.Note
    } elseif ($run.Gone -ge 0) {
        $state = ('gone {0:n1} s after it came up' -f (($run.Gone - $run.Up) / 1000))
    } elseif (-not $window) {
        $state = 'running, but no window'
    } else {
        $state = "running, window `"$title`""
    }
    $ok = $run.Pol -ne 0 -and $run.Gone -lt 0 -and $window
    if (-not $ok) { $failed++ }
    Write-Host ("#{0}  VanaCore.exe {1,-6} pol.exe {2,-6} {3}" -f $run.N, $run.Launcher, $(if ($run.Pol -ne 0) { $run.Pol } else { '-' }), $state) -ForegroundColor $(if ($ok) { 'Green' } else { 'Red' })
    if (-not $ok -and (Test-Path $log)) {
        $ids = @($run.Launcher)
        if ($run.Pol -ne 0) { $ids += $run.Pol }
        foreach ($id in $ids) {
            $lines = @(Select-String -Path $log -SimpleMatch "[$id]" | Select-Object -Last 6)
            if ($lines.Count -gt 0) { Write-Host "    logs\vanacore.log, process ${id}:" -ForegroundColor DarkGray }
            foreach ($line in $lines) {
                $text = $line.Line
                if ($text.Length -gt 200) { $text = $text.Substring(0, 200) }
                Write-Host "      $text" -ForegroundColor DarkGray
            }
        }
    }
}
Write-Host ''
if ($failed -eq 0) {
    Write-Host "All $Count PlayOnlines are running with a window." -ForegroundColor Green
} else {
    Write-Host "$failed of $Count didn't start or didn't stay." -ForegroundColor Red
}

if ($Close) {
    $left = 0
    foreach ($run in $runs) {
        if ($run.Pol -eq 0 -or $run.Gone -ge 0) { continue }
        try { Stop-Process -Id $run.Pol -Force -ErrorAction Stop } catch { $left++ }
    }
    if ($left -gt 0) {
        Write-Host "$left PlayOnlines couldn't be closed from here (they run as administrator, this PowerShell doesn't): close them by hand." -ForegroundColor Yellow
    } else {
        Start-Sleep -Seconds 1
        Remove-Item -Recurse -Force $folder -ErrorAction SilentlyContinue
    }
} else {
    Write-Host "They're left open: close them by hand (their settings copies are in $folder)."
}
if ($failed -gt 0) { exit 1 }
exit 0
