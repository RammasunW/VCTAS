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
$jpBase = 'D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8'
$jpLaa  = '969114CCD4BF08D23E1D45608F4AA12ED850C450D55754B8F6E986F48924B122'
$intlBase = '04E4DB72629EAA786FDD182AC224F4FD6D68806F5F4FE5C1FB5F756DC4DA11D7'
$intlLaa  = '80F9E0D9C0E4925D63F25FE07382A2AAC508E804E0C96F9051459B2103CCD27A'
$sourceHash = Get-ImageDigest $image
$expectedLaa = if ($sourceHash -eq $jpBase) { $jpLaa } elseif ($sourceHash -eq $intlBase) { $intlLaa } else {
    throw 'Expected the original JP 2004 or INTL 1.0 executable.'
}
$flags = [BitConverter]::ToInt32($image, 60) + 22
$image[$flags] = $image[$flags] -bor 0x20
if ((Get-ImageDigest $image) -ne $expectedLaa) {
    throw 'Unexpected expanded image.'
}
$file = [IO.File]::Open($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($destination),
    [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
try { $file.Write($image, 0, $image.Length) } finally { $file.Dispose() }
Get-FileHash -LiteralPath $destination
