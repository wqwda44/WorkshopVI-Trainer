param(
    [Parameter(Mandatory=$true)][string]$ModsDirectory,
    [switch]$InstallViceHook,
    [switch]$ReplaceViceHook
)
$ErrorActionPreference = 'Stop'
$packageMods = Join-Path $PSScriptRoot 'mods'
$sourceTrainer = Join-Path $packageMods 'WorkshopTrainer.asi'
if (!(Test-Path -LiteralPath $sourceTrainer -PathType Leaf)) { throw 'Extract the release ZIP before running Install.ps1.' }
$targetMods = [IO.Path]::GetFullPath($ModsDirectory)
if (Test-Path -LiteralPath $targetMods -PathType Leaf) { throw 'ModsDirectory must be a folder.' }
New-Item -ItemType Directory -Path $targetMods -Force | Out-Null
$hookTarget = Join-Path $targetMods 'ViceHook.dll'
$hookSource = Join-Path $packageMods 'ViceHook.dll'
if (!(Test-Path -LiteralPath $hookTarget) -and !$InstallViceHook) {
    throw 'ViceHook.dll is missing. Use -InstallViceHook to install the bundled compatible hook.'
}
if ($InstallViceHook -and (Test-Path -LiteralPath $hookTarget)) {
    if ((Get-FileHash -LiteralPath $hookTarget).Hash -ne (Get-FileHash -LiteralPath $hookSource).Hash -and !$ReplaceViceHook) {
        throw 'A different ViceHook.dll exists. Check its ABI or explicitly use -ReplaceViceHook to back it up and replace it.'
    }
}
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$backupRoot = Join-Path (Split-Path -Parent $targetMods) 'WorkshopTrainer-backups'
$backup = Join-Path $backupRoot $stamp
New-Item -ItemType Directory -Path $backup | Out-Null
$legacyDll = Join-Path $targetMods 'WorkshopTrainer.dll'
$targetTrainer = Join-Path $targetMods 'WorkshopTrainer.asi'
# Keep the existing CNF entry point; all other installations use ViceHook's .asi loader.
if (Test-Path -LiteralPath $legacyDll) { $targetTrainer = $legacyDll }
$otherEntry = if ($targetTrainer -eq $legacyDll) { Join-Path $targetMods 'WorkshopTrainer.asi' } else { $legacyDll }
if (Test-Path -LiteralPath $otherEntry) {
    throw 'Both WorkshopTrainer.dll and WorkshopTrainer.asi exist. Keep one entry point before updating.'
}
$replaced = @()
$added = @()
try {
    foreach ($pair in @(@($sourceTrainer,$targetTrainer),@($hookSource,$hookTarget))) {
        if ($pair[1] -eq $hookTarget -and !$InstallViceHook) { continue }
        if (Test-Path -LiteralPath $pair[1]) {
            Copy-Item -LiteralPath $pair[1] -Destination (Join-Path $backup ([IO.Path]::GetFileName($pair[1])))
            $replaced += $pair[1]
        } else { $added += $pair[1] }
        Copy-Item -LiteralPath $pair[0] -Destination $pair[1] -Force
        if ((Get-FileHash -LiteralPath $pair[0]).Hash -ne (Get-FileHash -LiteralPath $pair[1]).Hash) { throw 'Copy verification failed.' }
    }
    $dataTarget = Join-Path $targetMods 'WorkshopTrainer'
    New-Item -ItemType Directory -Path $dataTarget -Force | Out-Null
    # Catalogues and bundled appearance assets only. Preserve all existing data and settings.
    # The bundled language files and their templates (lang\) are the package's own: they are updated, the old copy
    # going to the backup; your own translation files there are never touched.
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $packageMods 'WorkshopTrainer') -Recurse -File) {
        $relative = $file.FullName.Substring((Join-Path $packageMods 'WorkshopTrainer').Length).TrimStart('\')
        $destination = Join-Path $dataTarget $relative
        $bundledLang = $relative.StartsWith('lang\', [StringComparison]::OrdinalIgnoreCase)
        if (Test-Path -LiteralPath $destination) {
            if (!$bundledLang) { continue }
            if ((Get-FileHash -LiteralPath $destination).Hash -eq (Get-FileHash -LiteralPath $file.FullName).Hash) { continue }
            $saved = Join-Path (Join-Path $backup 'WorkshopTrainer') $relative
            New-Item -ItemType Directory -Path (Split-Path -Parent $saved) -Force | Out-Null
            Copy-Item -LiteralPath $destination -Destination $saved
        }
        New-Item -ItemType Directory -Path (Split-Path -Parent $destination) -Force | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
    }
    # A copy of the installer stays with the trainer: started from there, it checks GitHub for updates.
    $setup = Join-Path $PSScriptRoot 'WorkshopVI-Setup.exe'
    if (Test-Path -LiteralPath $setup -PathType Leaf) {
        Copy-Item -LiteralPath $setup -Destination (Join-Path $dataTarget 'WorkshopVI-Setup.exe') -Force
    }
} catch {
    $failure = $_
    foreach ($file in $replaced) { Copy-Item -LiteralPath (Join-Path $backup ([IO.Path]::GetFileName($file))) -Destination $file -Force }
    foreach ($file in $added) { if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file } }
    throw $failure
}
Write-Output "Installed Workshop Trainer in $targetMods. Backup: $backup"
Write-Output 'Start your runner normally. Game build 1.0.2.1 and a compatible ViceHook ABI are required. Menu: F3.'
Write-Output 'WorkshopVI community: https://t.me/WorkshopVI'
