function Get-BindingProfile([string]$Path,[byte[]]$LiveTable) {
    $raw=[IO.File]::ReadAllBytes($Path)
    $sha=[Security.Cryptography.SHA256]::Create()
    try {
        $full=[BitConverter]::ToString($sha.ComputeHash($raw)).Replace('-','')
        # JP v3 is written in text mode. Decode CRLF only inside the fixed-size table.
        $table=New-Object byte[] 1412
        $i=0
        for($j=0;$j -lt $table.Length;$j++){
            if($raw[$i] -eq 13 -and $raw[$i+1] -eq 10){$i++}
            if($i -ge $raw.Length){throw 'Short settings file'}
            $table[$j]=$raw[$i++]
        }
        if([BitConverter]::ToUInt32($table,0) -ne 3 -or $raw.Length-$i -lt 48 -or
           [Text.Encoding]::ASCII.GetString($raw,$i,48) -cne 'stuffmorestuffevenmostuffmorestuffevenmostufstuf'){throw 'Unsupported JP control layout'}
        for($n=0;$n -lt 176;$n++){
            $code=[BitConverter]::ToUInt32($table,4+8*$n)
            $order=[BitConverter]::ToUInt32($table,8+8*$n)
            if($order -gt 4 -or $code -gt 1056){throw 'Unexpected control slot'}
        }
        if($LiveTable){
            for($n=0;$n -lt 176;$n++){
                [Array]::Copy($table,4+8*$n,$LiveTable,32*($n%44)+8*[math]::Floor($n/44),8)
            }
        }
        [pscustomobject]@{Layout='JP3-44x4';Settings=$full;Other=[BitConverter]::ToString($sha.ComputeHash($raw,$i,$raw.Length-$i)).Replace('-','');Bindings=[BitConverter]::ToString($sha.ComputeHash($table)).Replace('-','')}
    } finally {$sha.Dispose()}
}
function Confirm-BindingProfile($Original,$Local,[string]$Expected) {
    if(!$Original -or $Original.Layout -ne $Local.Layout -or $Original.Settings -ne $Expected -or
       $Original.Other -ne $Local.Other -or $Original.Bindings -eq $Local.Bindings){
        throw 'Cannot confirm a bindings-only change. Check the original settings profile, resolution and sensitivity.'
    }
}
