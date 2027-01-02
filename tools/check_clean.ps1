# Stops what must never be published: keys, type mappings, files read from the game and paths of someone's computer.
#   check_clean.ps1            the files git follows here
#   check_clean.ps1 <folder>   every file of a folder, such as the one of a release
# The key in the .env of this computer, if there is one, is also looked for in every form it could take.
param([string]$Folder)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if ($Folder) { $files = @(Get-ChildItem $Folder -Recurse -File -Force | ForEach-Object FullName) }
else { $files = @(git -C $root -c core.quotepath=off ls-files | ForEach-Object { Join-Path $root $_ } | Where-Object { Test-Path $_ -PathType Leaf }) }
if (!$files) { throw 'No file to check.' }

$latin = [Text.Encoding]::GetEncoding(28591)
$key = $null
if (Test-Path "$root\.env") { $key = [regex]::Match((Get-Content "$root\.env" -Raw), 'VAL_AES_KEY\s*=\s*"?(?:0x)?([0-9a-fA-F]{64})').Groups[1].Value }
$forms = @()
if ($key) {
    $bytes = [byte[]](0..31 | ForEach-Object { [Convert]::ToByte($key.Substring($_ * 2, 2), 16) })
    $forms = @($latin.GetString($bytes), [Convert]::ToBase64String($bytes).TrimEnd('='))
}
$fromGame = '\.(usmap|pak|ucas|utoc|sig|uasset|uexp|ubulk|umap|wem|bnk|pck|weapon|hands|agent|buddy|finisher|skins|icons|map|air|bot|fx|hud|spike|abilities|tex|sounds|voices|version)$'
$found = @()
foreach ($f in $files) {
    if ($f -match $fromGame -or (Split-Path $f -Leaf) -eq '.env') { $found += "$f : a file of the game or of this computer"; continue }
    $raw = $latin.GetString([IO.File]::ReadAllBytes($f))
    # A hash of 64 digits has the same look as a key, and none is needed in this repository. Compiled libraries of others are full of them,
    # and .NET names its constants with them: there, only the texts of ours count.
    # Without a letter it is a table of numbers.
    $name = Split-Path $f -Leaf
    $library = $name -match '\.(dll|exe)$'
    if ((!$library -or $name -eq 'AimHaven.exe') -and $raw -match '(?<![0-9a-fA-F])(?=[0-9]*[a-fA-F])[0-9a-fA-F]{64}(?![0-9a-fA-F])') { $found += "$f : 64 hexadecimal digits, as a key" }
    if ((!$library -or $name -in 'AimHaven.exe', 'extractor.dll') -and $raw -match '(?=([0-9]\x00)*[a-fA-F]\x00)([0-9a-fA-F]\x00){64}') { $found += "$f : 64 hexadecimal digits, as a key" }
    foreach ($text in $raw, $raw.Replace("`0", '')) {
        if (!$library -and $text -match '(?<![0-9a-fA-F])0x[0-9a-fA-F]{64}') { $found += "$f : 64 hexadecimal digits, as a key" }
        if (!$library -and $text -match '(0x[0-9a-fA-F]{2}\s*,\s*){31}0x[0-9a-fA-F]{2}(?!\s*,\s*0x)') { $found += "$f : 32 bytes, as a key" }
        if ($key -and ($text -replace '(0x|[\s,_-])', '').IndexOf($key, [StringComparison]::OrdinalIgnoreCase) -ge 0) { $found += "$f : THE KEY" }
        foreach ($form in $forms) { if ($text.Contains($form)) { $found += "$f : THE KEY, in another form" } }
        if ($env:USERNAME -and $text -match "(?i)Users[\\/]+$([regex]::Escape($env:USERNAME))[\\/]") { $found += "$f : a path of this computer" }
    }
}
# what was deleted is still in the history, and goes along
if (!$Folder) {
    $old = @(git -C $root log --format=%h HEAD -- '*.usmap' '.env' '*/.env' 'tools/extractor/GameFiles' '*.pak' '*.ucas' '*.weapon' '*.map' 2>$null)
    if ($old) { $found += "history: a file of the game or of this computer in $($old -join ', ')" }
}
if ($found) { $found | Sort-Object -Unique; throw "$(@($found | Sort-Object -Unique).Count) things that cannot be published." }
"Clean: $($files.Count) files, no key and nothing of the game$(if (!$key) { ' (no .env here to compare with)' })."
