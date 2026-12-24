# Keep a stable per-user location across extractions. Only load the packaged
# image or a previously registered copy with identical code and data.
function Resolve-VCTASProbe([string]$Build,[string]$Name) {
    $source=Join-Path $Build $Name
    $hash=(Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $base=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'VCTAS\JP'
    $cache=Join-Path $base $Name
    $reference="$cache.path"
    $paths=@()
    try {
        [void][IO.Directory]::CreateDirectory($base)
        if(!(Test-Path -LiteralPath $cache) -or (Get-FileHash -LiteralPath $cache).Hash -ne $hash){
            $tmp="$cache.$([guid]::NewGuid()).tmp"
            try{
                [IO.File]::Copy($source,$tmp)
                if((Get-FileHash -LiteralPath $tmp).Hash -ne $hash){throw 'Probe copy mismatch'}
                if([IO.File]::Exists($cache)){[IO.File]::Replace($tmp,$cache,[NullString]::Value)}
                else{[IO.File]::Move($tmp,$cache)}
            }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
        }
        $paths+=$cache
    }catch{Write-Verbose "Probe cache unavailable: $_"}
    $paths+=$source
    if([IO.File]::Exists($reference)){
        $candidate=[IO.File]::ReadAllText($reference).Trim()
        if($candidate -match '^[A-Za-z]:\\' -and [IO.Path]::GetFileName($candidate) -eq $Name){$paths+=$candidate}
    }
    $last=9
    foreach($file in ($paths|Select-Object -Unique)){
        if(![IO.File]::Exists($file)){continue}
        $actual=(Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
        if($actual -ne $hash){
            # RC3 reproducibility pair. Both hashes pinned, only PE timestamp bytes differ.
            if($Name -ne 'tas-jp-probe.dll' -or
               $hash -ne '259FE3529283FA9E85E1D2040850F5C976DEB06666C0FF320547C2F652671B7D' -or
               $actual -ne 'BA114009690AA5B156E49E1007FD6C2F8C7BFBB1BFF5A3C8E45ADDC22368E09A'){continue}
        }
        & (Join-Path $Build 'probe-check.exe') $file
        $last=$LASTEXITCODE
        if($last -eq 0){
            if($file -eq $source -and ![IO.File]::Exists($reference)){
                try{[IO.File]::WriteAllText($reference,$source)}catch{Write-Verbose "Could not remember probe path"}
            }
            return $file
        }
        if($last -ne 126){break}
    }
    if($last -eq 126){
        throw 'Windows error 126 registering the game hook. Save work, sign out of Windows and sign back in, then retry. Keep the complete ZIP extracted. / Windows 错误 126。请保存工作，注销 Windows 后重新登录并重试。'
    }
    throw "Probe preflight failed ($last). Check the extracted files."
}