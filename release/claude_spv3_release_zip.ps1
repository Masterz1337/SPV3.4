# SPV3.4 release zip. Written by Claude 2026-12-03. Run from _claude_spv3_release_zip.bat in the SPV3.4 folder.
# Reads spv3_release_files.txt (next to this script), checks every file is there, then writes one zip with a top
# folder "SPV3.4\". Nothing in the SPV3.4 folder is changed. The zip is written as <name>.partial and renamed when done.
# -CopyTo <folder> (used by _claude_spv3_fresh_pc_pack.bat): same list and checks, but copies the files into that folder
# instead of zipping them (files already there at the same size and date are skipped), so a test folder and the
# release zip always hold the same files.
param(
    [Parameter(Mandatory = $true)][string]$Spv,
    [string]$OutDir = "",
    [string]$CopyTo = "",
    [Parameter(Mandatory = $true)][string]$Log,
    [string]$Level = "Optimal"
)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$listFile = Join-Path $here "spv3_release_files.txt"
$readme = Join-Path $here "README.txt"
$top = "SPV3.4"

# The log is kept in memory and written once at the end, with retries: Dropbox locks a file for a moment while it syncs
# it, so writing it line by line can fail (2026-12-03). If it still can't be written, it goes to %TEMP% instead.
$script:logLines = New-Object System.Collections.Generic.List[string]
function Say([string]$s) { Write-Host $s; $script:logLines.Add($s) }
function Write-Log {
    for ($i = 0; $i -lt 20; $i++) {
        try { [System.IO.File]::WriteAllLines($Log, $script:logLines.ToArray()); return } catch { Start-Sleep -Milliseconds 500 }
    }
    $tmp = Join-Path $env:TEMP (Split-Path -Leaf $Log)
    try { [System.IO.File]::WriteAllLines($tmp, $script:logLines.ToArray()); Write-Host ("(the log could not be written in the SPV3.4 folder - it is in " + $tmp + ")") } catch { }
}
function Fail([string]$s) { Say ("RESULT: FAILED - " + $s); Write-Log; exit 1 }
trap { Say ("RESULT: FAILED - " + $_.Exception.Message + " (line " + $_.InvocationInfo.ScriptLineNumber + ")"); Write-Log; exit 1 }
function Like([string]$path, [string]$pattern) {
    $p = $pattern.Replace('/', '\')
    if ($p.Contains('\')) { return $path -like $p }
    return ((Split-Path -Leaf $path) -like $p)
}

$dest = $OutDir; if ($CopyTo -ne "") { $dest = $CopyTo }
if ($dest -eq "") { Write-Host "give -OutDir or -CopyTo"; exit 1 }
Say ("SPV3.4 release " + $(if ($CopyTo -ne "") { "copy" } else { "zip" }) + " - " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss"))
$Spv = (Resolve-Path -LiteralPath $Spv).Path.TrimEnd('\')
Say ("source      : " + $Spv)
if ($dest.Length -ge 2 -and $dest.Substring(0, 2).ToUpper() -eq "E:") { Fail "the E: drive is not used - give another folder" }
if ($dest.StartsWith((Split-Path -Parent $Spv), [StringComparison]::OrdinalIgnoreCase) -or $dest -like "*\Dropbox\*") { Fail "the output must not go inside Dropbox (it is many GB) - give another folder" }
if (-not (Test-Path -LiteralPath $listFile)) { Fail ("file list not found: " + $listFile) }

# ---- read the list
$adds = New-Object System.Collections.Generic.List[object]
$excl = New-Object System.Collections.Generic.List[string]
$problems = New-Object System.Collections.Generic.List[string]
foreach ($raw in Get-Content -LiteralPath $listFile -Encoding UTF8) {
    $line = $raw.Trim()
    if ($line -eq "" -or $line.StartsWith("#")) { continue }
    if ($line.StartsWith("!")) { $excl.Add($line.Substring(1).Trim()); continue }
    $rename = $null
    if ($line.Contains("->")) { $parts = $line -split "->", 2; $line = $parts[0].Trim(); $rename = $parts[1].Trim() }
    $adds.Add(@{ Spec = $line; Rename = $rename })
}

$files = New-Object System.Collections.Generic.List[object]
$seen = @{}
foreach ($a in $adds) {
    $spec = $a.Spec.Replace('/', '\')
    $found = @()
    if ($spec.EndsWith('\**')) {
        $dir = Join-Path $Spv $spec.Substring(0, $spec.Length - 3)
        if (Test-Path -LiteralPath $dir -PathType Container) { $found = @(Get-ChildItem -LiteralPath $dir -Recurse -File -Force) }
    } elseif ($spec.Contains('*') -or $spec.Contains('?')) {
        $dir = Join-Path $Spv (Split-Path -Parent $spec)
        $pat = Split-Path -Leaf $spec
        if (Test-Path -LiteralPath $dir -PathType Container) { $found = @(Get-ChildItem -LiteralPath $dir -File -Force | Where-Object { $_.Name -like $pat }) }
    } else {
        $p = Join-Path $Spv $spec
        if (Test-Path -LiteralPath $p -PathType Leaf) { $found = @(Get-Item -LiteralPath $p -Force) }
    }
    $kept = 0
    foreach ($f in $found) {
        $rel = $f.FullName.Substring($Spv.Length + 1)
        $skip = $false
        foreach ($x in $excl) { if (Like $rel $x) { $skip = $true; break } }
        if ($skip) { continue }
        $name = $rel
        if ($a.Rename) { $parent = Split-Path -Parent $rel; if ($parent) { $name = $parent + '\' + $a.Rename } else { $name = $a.Rename } }
        $key = $name.ToLowerInvariant()
        if ($seen.ContainsKey($key)) { $problems.Add("listed twice: " + $name); continue }
        $seen[$key] = $true
        $files.Add(@{ Source = $f.FullName; Name = $name; Size = $f.Length; Time = $f.LastWriteTime })
        $kept++
    }
    if ($kept -eq 0) { $problems.Add("MISSING: " + $a.Spec) }
}

# ---- checks that the release pieces are the right ones
$dll = Join-Path $Spv "dinput8.dll"; $pdll = Join-Path $Spv "dinput8_portable.dll"
if ((Test-Path -LiteralPath $dll) -and (Test-Path -LiteralPath $pdll)) {
    if ((Get-Item -LiteralPath $dll).LastWriteTime -gt (Get-Item -LiteralPath $pdll).LastWriteTime) {
        $problems.Add("dinput8.dll was changed after dinput8_portable.dll was made - the portable copy needs remaking from it first")
    }
    $text = [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($pdll))
    if ($text.Contains('<Path>$(CommonAppData)') -or -not $text.Contains('<Path>$(WorkingDirectory)')) { $problems.Add("dinput8_portable.dll is not the portable build") }
}
$exe = Join-Path $Spv "haloce.exe"; $gexe = Join-Path $Spv "haloce_gpu.exe"
if ((Test-Path -LiteralPath $exe) -and (Test-Path -LiteralPath $gexe)) {
    if ((Get-Item -LiteralPath $exe).LastWriteTime -gt (Get-Item -LiteralPath $gexe).LastWriteTime) {
        $problems.Add("haloce.exe was changed after haloce_gpu.exe was made - the GPU copy needs remaking from it first")
    }
    $text = [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($gexe))
    if (-not $text.Contains("NvOptimusEnablement")) { $problems.Add("haloce_gpu.exe has no high-performance GPU marker") }
}
if (-not (Test-Path -LiteralPath $readme)) { $problems.Add("README.txt not found next to the script") }

$total = 0L; foreach ($f in $files) { $total += $f.Size }
Say ("files       : " + $files.Count + ", " + [math]::Round($total / 1GB, 2) + " GB before compression")
if ($problems.Count -gt 0) {
    foreach ($p in $problems) { Say ("  " + $p) }
    Fail ([string]$problems.Count + " problem(s) above - no zip made")
}

# ---- room on the destination drive (the zip is never bigger than the files)
New-Item -ItemType Directory -Force -Path $dest | Out-Null
$need = $total
if ($CopyTo -ne "") {
    $need = 0L
    foreach ($f in $files) { $t = Join-Path $CopyTo $f.Name; if (-not (Test-Path -LiteralPath $t)) { $need += $f.Size } elseif ((Get-Item -LiteralPath $t -Force).Length -lt $f.Size) { $need += $f.Size - (Get-Item -LiteralPath $t -Force).Length } }
}
$drive = New-Object System.IO.DriveInfo ([System.IO.Path]::GetPathRoot((Resolve-Path -LiteralPath $dest).Path))
if ($drive.AvailableFreeSpace -lt ($need + 1GB)) { Fail ("not enough room on " + $drive.Name + ": " + [math]::Round($drive.AvailableFreeSpace / 1GB, 1) + " GB free, up to " + [math]::Round($need / 1GB, 1) + " GB needed") }

# ---- copy mode: fill a folder instead of writing a zip
if ($CopyTo -ne "") {
    $CopyTo = (Resolve-Path -LiteralPath $CopyTo).Path.TrimEnd('\')
    Say ("copying to  : " + $CopyTo)
    $copied = 0; $same = 0
    $all = New-Object System.Collections.Generic.List[object]
    foreach ($f in $files) { $all.Add($f) }
    $all.Add(@{ Source = $readme; Name = "README.txt"; Size = (Get-Item -LiteralPath $readme).Length; Time = (Get-Item -LiteralPath $readme).LastWriteTime })
    foreach ($f in $all) {
        $t = Join-Path $CopyTo $f.Name
        if (Test-Path -LiteralPath $t) {
            $ti = Get-Item -LiteralPath $t -Force
            if ($ti.Length -eq $f.Size -and [math]::Abs(($ti.LastWriteTime - $f.Time).TotalSeconds) -lt 3) { $same++; continue }
            if ($ti.Attributes -band [System.IO.FileAttributes]::Hidden) { $ti.Attributes = $ti.Attributes -band (-bnot [System.IO.FileAttributes]::Hidden) }
        }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $t) | Out-Null
        try { Copy-Item -LiteralPath $f.Source -Destination $t -Force } catch { Fail ("could not copy " + $f.Name + ": " + $_.Exception.Message + " (is the game running from that folder?)") }
        (Get-Item -LiteralPath $t -Force).LastWriteTime = $f.Time
        $copied++
        if ($f.Size -gt 100MB) { Say ("  " + $f.Name) }
    }
    $he = Join-Path $CopyTo "haloce.exe"
    if (Test-Path -LiteralPath $he) { $hi = Get-Item -LiteralPath $he -Force; $hi.Attributes = $hi.Attributes -bor [System.IO.FileAttributes]::Hidden }
    # files in the folder that the list does not have are left alone (they may be the player's own, e.g. profile\)
    $listed = @{}; foreach ($f in $all) { $listed[$f.Name.ToLowerInvariant()] = $true }
    $extra = @(Get-ChildItem -LiteralPath $CopyTo -Recurse -File -Force | Where-Object { $_.FullName.Substring($CopyTo.Length + 1) -notlike "profile\*" -and -not $listed.ContainsKey($_.FullName.Substring($CopyTo.Length + 1).ToLowerInvariant()) })
    foreach ($x in $extra) { Say ("  not on the list (left there): " + $x.FullName.Substring($CopyTo.Length + 1)) }
    Say ("copied      : " + $copied + " file(s), " + $same + " already up to date")
    Say ("RESULT: OK - " + $CopyTo)
    Write-Log
    exit 0
}

# ---- write the zip
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$stamp = Get-Date -Format "yyyy-MM-dd"
$OutDir = $dest
$zipPath = Join-Path $OutDir ("SPV3.4_" + $stamp + ".zip")
$partial = $zipPath + ".partial"
if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }
$lvl = [System.IO.Compression.CompressionLevel]::$Level
Say ("writing     : " + $zipPath + " (compression " + $Level + ")")
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$fs = [System.IO.File]::Open($partial, [System.IO.FileMode]::CreateNew)
$zip = New-Object System.IO.Compression.ZipArchive($fs, [System.IO.Compression.ZipArchiveMode]::Create)
$buf = New-Object byte[] (4MB)
$done = 0L; $i = 0
try {
    $entries = New-Object System.Collections.Generic.List[object]
    foreach ($f in $files) { $entries.Add($f) }
    $entries.Add(@{ Source = $readme; Name = "README.txt"; Size = (Get-Item -LiteralPath $readme).Length; Time = (Get-Date) })
    foreach ($f in $entries) {
        $i++
        $name = ($top + "\" + $f.Name).Replace('\', '/')
        Write-Progress -Activity "SPV3.4 release zip" -Status ($f.Name) -PercentComplete ([math]::Min(100, [int](100 * $done / [math]::Max(1, $total))))
        $e = $zip.CreateEntry($name, $lvl)
        $e.LastWriteTime = $f.Time
        $in = [System.IO.File]::Open($f.Source, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
        $out = $e.Open()
        try { while (($n = $in.Read($buf, 0, $buf.Length)) -gt 0) { $out.Write($buf, 0, $n) } }
        finally { $out.Dispose(); $in.Dispose() }
        $done += $f.Size
        if ($f.Size -gt 100MB) { Say ("  " + $f.Name + "  (" + [math]::Round($done / 1GB, 1) + " of " + [math]::Round($total / 1GB, 1) + " GB, " + [int]$sw.Elapsed.TotalMinutes + " min)") }
    }
} catch {
    $zip.Dispose(); $fs.Dispose()
    Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
    Fail ("while writing " + $name + ": " + $_.Exception.Message)
}
$zip.Dispose(); $fs.Dispose()
Write-Progress -Activity "SPV3.4 release zip" -Completed

# ---- check the zip reads back with every file at its full size
$bad = 0
$check = [System.IO.Compression.ZipFile]::OpenRead($partial)
try {
    $bySize = @{}; foreach ($e in $check.Entries) { $bySize[$e.FullName.ToLowerInvariant()] = $e.Length }
    foreach ($f in $files) {
        $k = ($top + "/" + $f.Name.Replace('\', '/')).ToLowerInvariant()
        if (-not $bySize.ContainsKey($k) -or $bySize[$k] -ne $f.Size) { Say ("  WRONG IN ZIP: " + $f.Name); $bad++ }
    }
    $count = $check.Entries.Count
} finally { $check.Dispose() }
if ($bad -gt 0) { Fail ([string]$bad + " file(s) wrong in the zip - it was kept as " + $partial + " for a look") }

if (Test-Path -LiteralPath $zipPath) { Move-Item -LiteralPath $zipPath -Destination ($zipPath + ".old") -Force }
Move-Item -LiteralPath $partial -Destination $zipPath
$zipSize = (Get-Item -LiteralPath $zipPath).Length

# ---- file list next to the zip
$listOut = Join-Path $OutDir ("SPV3.4_" + $stamp + " - file list.txt")
$lines = New-Object System.Collections.Generic.List[string]
$lines.Add("SPV3.4 release zip - " + (Get-Date -Format "yyyy-MM-dd HH:mm") + " - " + $count + " files, " + [math]::Round($total / 1GB, 2) + " GB unpacked, " + [math]::Round($zipSize / 1GB, 2) + " GB zipped")
$lines.Add("")
foreach ($f in ($files | Sort-Object { $_.Name })) {
    $from = $f.Source.Substring($Spv.Length + 1)
    $note = ""; if ($from -ne $f.Name) { $note = "   (from " + $from + ")" }
    $lines.Add(("{0,-60} {1,15:N0}{2}" -f $f.Name, $f.Size, $note))
}
Set-Content -LiteralPath $listOut -Value $lines -Encoding UTF8

Say ("zip         : " + [math]::Round($zipSize / 1GB, 2) + " GB, " + $count + " files, checked, " + [int]$sw.Elapsed.TotalMinutes + " min")
Say ("file list   : " + $listOut)
Say ("RESULT: OK - " + $zipPath)
Write-Log
exit 0
