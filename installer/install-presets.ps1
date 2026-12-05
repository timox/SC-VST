param([string]$Destination = (Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'TimoxVasio\SC FX\Presets'))
$ErrorActionPreference = 'Stop'
[IO.Directory]::CreateDirectory($Destination) | Out-Null
foreach ($source in Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'Presets') -Filter '*.scfx' -File) {
    $target = Join-Path $Destination $source.Name
    if ([IO.File]::Exists($target)) { continue }
    try { [IO.File]::Copy($source.FullName, $target, $false) }
    catch [IO.IOException] {
        if (($_.Exception.HResult -band 0xffff) -notin 80,183) { throw }
    }
}
