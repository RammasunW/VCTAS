[CmdletBinding()]
param([Parameter(Mandatory)][string]$SourceFolder,
      [Parameter(Mandatory)][string]$CopyFolder)
$ErrorActionPreference = 'Stop'
# Only create a missing executable in a pre-existing game copy. Never overwrite.
$source = Join-Path $SourceFolder 'gta-vc.exe'
$destination = Join-Path $CopyFolder 'gta-vc.exe'
if (!(Test-Path -LiteralPath (Join-Path $CopyFolder 'data\main.scm') -PathType Leaf) -or
    !(Test-Path -LiteralPath (Join-Path $CopyFolder 'models\gta3.img') -PathType Leaf)) {
    throw 'Copy the game folder contents except gta-vc.exe into a separate folder first.'
}
$image = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $source).ProviderPath)
function Get-ImageDigest([byte[]]$Bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($Bytes)).Replace('-', '') }
    finally { $sha.Dispose() }
}
if ((Get-ImageDigest $image) -ne 'D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8') {
    throw 'Expected the original JP 2004 executable.'
}
$flags = [BitConverter]::ToInt32($image, 60) + 22
$image[$flags] = $image[$flags] -bor 0x20
if ((Get-ImageDigest $image) -ne '969114CCD4BF08D23E1D45608F4AA12ED850C450D55754B8F6E986F48924B122') {
    throw 'Unexpected expanded image.'
}
$file = [IO.File]::Open($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($destination),
    [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try { $file.Write($image, 0, $image.Length) } finally { $file.Dispose() }
Get-FileHash -LiteralPath $destination
