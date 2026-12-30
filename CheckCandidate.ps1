$ErrorActionPreference='Stop'
$dir=Join-Path $PSScriptRoot 'bin\candidate'
$test=Join-Path $dir 'StartupTest.exe'
function Invoke-CandidateCheck($file,$arg,$expect=0){
    $p=Start-Process -FilePath (Join-Path $dir $file) -ArgumentList $arg -WorkingDirectory $dir -WindowStyle Hidden -PassThru -Wait
    if($p.ExitCode -ne $expect){throw "$file $arg exit $($p.ExitCode), expected $expect"}
}
Invoke-CandidateCheck 'MetroStart.exe' '/unit'
'Gesture and helper lease tests OK'
Invoke-CandidateCheck 'StartupTest.exe' '/input-status' 4
$batch=@()
try {
    for($i=0;$i -lt 8;$i++){
        $batch+=Start-Process -FilePath $test -ArgumentList '/resident' -WorkingDirectory $dir -WindowStyle Hidden -PassThru
    }
    $limit=(Get-Date).AddSeconds(18)
    do{
        Start-Sleep -Milliseconds 150
        $alive=@($batch|Where-Object {!$_.HasExited})
    }while($alive.Count -gt 1 -and (Get-Date) -lt $limit)
    if($alive.Count -ne 1){throw "Expected one resident, got $($alive.Count)"}
    if(@($batch|Where-Object {$_.HasExited -and $_.ExitCode -eq 22}).Count -ne 7){throw 'Duplicate detection failed'}
    Invoke-CandidateCheck 'StartupTest.exe' '/input-status' 3
    '8 launches -> 1 hidden test resident, 7 duplicates detected, hooks disabled'
    $log=Join-Path $env:LOCALAPPDATA 'MetroStart\startup-test.log'
    $prefix="pid=$($alive[0].Id) "
    $limit=(Get-Date).AddSeconds(15)
    $checks=0
    do {
        Invoke-CandidateCheck 'StartupTest.exe' '/input-status' 3
        $checks++
        Start-Sleep -Milliseconds 150
        $line=if(Test-Path $log){Get-Content $log -Tail 1}
    }until($line -like "$prefix*" -or (Get-Date) -gt $limit)
    if($line -notlike "$prefix*" -or $checks -lt 2 -or $line -notmatch ' apps=(\d+) ' -or [int]$Matches[1] -le 9){throw 'Background startup failed'}
    "$checks successful responses during startup. $line"
} finally {
    Invoke-CandidateCheck 'StartupTest.exe' '/exit'
}
foreach($p in $batch){if(!$p.WaitForExit(5000)){throw 'Test resident did not close'}}
Invoke-CandidateCheck 'StartupTest.exe' '/input-status' 4
'Test resident shutdown OK'

