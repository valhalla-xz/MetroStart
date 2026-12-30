# Run in elevated Windows PowerShell for the same account. Does not launch the UI.
param(
 [Parameter(Mandatory)][ValidateSet("Enable","Disable")][string]$Mode,
 [Parameter(Mandatory)][string]$UserSid,
 [string]$ExpectedHash
)
$ErrorActionPreference='Stop'
$id=[Security.Principal.WindowsIdentity]::GetCurrent()
if($id.User.Value -ne $UserSid -or !([Security.Principal.WindowsPrincipal]::new($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){exit 10}
$dir=Join-Path ([Environment]::GetFolderPath('ProgramFiles')) 'MetroStart81'
$exe=Join-Path $dir 'MetroInput.exe'
$ui=Join-Path $PSScriptRoot 'MetroStart.exe'
$taskName="MetroStart81-Input-$UserSid"
$description='MetroStart 8.1 - Win key and Start button for the signed-in user'
$existing=Get-ScheduledTask -TaskPath '\' -TaskName $taskName -ErrorAction SilentlyContinue
if($existing -and ($existing.Description -ne $description -or $existing.Actions.Count -ne 1 -or $existing.Actions[0].Execute -ne $exe -or $existing.Actions[0].Arguments -ne ('/client "'+$ui+'"'))){exit 11}
if(Test-Path -LiteralPath $dir){
    if((Get-Item -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint){exit 12}
    if((Test-Path -LiteralPath $exe) -and ((Get-Item -LiteralPath $exe).Attributes -band [IO.FileAttributes]::ReparsePoint)){exit 12}
}
function Stop-MetroInputTask {
    Stop-ScheduledTask -InputObject $existing
    for($i=0;$i -lt 50;$i++){
        if((Get-ScheduledTask -TaskPath '\' -TaskName $taskName).State -ne 'Running'){return}
        Start-Sleep -Milliseconds 100
    }
    throw 'MetroInput did not stop in time.'
}
if($Mode -eq 'Disable'){
    if($existing){
        Stop-MetroInputTask
        Unregister-ScheduledTask -TaskName $taskName -TaskPath '\' -Confirm:$false
        if(Test-Path -LiteralPath $exe){Remove-Item -LiteralPath $exe}
        if((Test-Path -LiteralPath $dir) -and !(Get-ChildItem -LiteralPath $dir -Force)){[IO.Directory]::Delete($dir)}
    }
    exit 0
}
$source=Join-Path $PSScriptRoot 'bin\MetroInput.exe'
if(!$ExpectedHash -or (Get-FileHash -LiteralPath $source).Hash -ne $ExpectedHash){exit 13}
if(!(Test-Path -LiteralPath $ui -PathType Leaf) -or $ui.Contains('$(')){exit 14}
if(!$existing -and (Test-Path -LiteralPath $dir)){exit 15}
if(!$existing){New-Item -ItemType Directory -Path $dir | Out-Null}
$staged=Join-Path $dir ([Guid]::NewGuid().ToString('N')+'.tmp')
try {
    [IO.File]::WriteAllBytes($staged,[IO.File]::ReadAllBytes($source))
    if((Get-FileHash -LiteralPath $staged).Hash -ne $ExpectedHash){throw 'Helper changed during installation'}
    if($existing){Stop-MetroInputTask}
    if(Test-Path -LiteralPath $exe){[IO.File]::Replace($staged,$exe,($staged+'.old'))}else{[IO.File]::Move($staged,$exe)}
    $action=New-ScheduledTaskAction -Execute $exe -Argument ('/client "'+$ui+'"') -WorkingDirectory $dir
    $trigger=New-ScheduledTaskTrigger -AtLogOn -User $id.Name
    $principal=New-ScheduledTaskPrincipal -UserId $id.Name -LogonType Interactive -RunLevel Highest
    $settings=New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable
    Register-ScheduledTask -TaskPath '\' -TaskName $taskName -Description $description -Action $action -Trigger $trigger -Principal $principal -Settings $settings -Force | Out-Null
    Start-ScheduledTask -TaskName $taskName -TaskPath '\'
} catch {
    if($existing -and (Test-Path -LiteralPath $exe)){
        Start-ScheduledTask -TaskName $taskName -TaskPath '\' -ErrorAction Continue
    }
    throw
} finally {
    # The old image can still be mapped after the task stops. Cleanup must not block startup.
    $backup=$staged+'.old'
    for($i=0;$i -lt 10 -and (Test-Path -LiteralPath $backup);$i++){
        try { Remove-Item -LiteralPath $backup; break }
        catch { Start-Sleep -Milliseconds 200 }
    }
    if(Test-Path -LiteralPath $backup){Write-Warning 'Previous helper file is still in use.'}
    if(Test-Path -LiteralPath $staged){Remove-Item -LiteralPath $staged}
}

