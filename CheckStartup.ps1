$ErrorActionPreference='Stop'
$exe=Join-Path $PSScriptRoot 'MetroStart.exe'
$helper=Join-Path $env:ProgramFiles 'MetroStart81\MetroInput.exe'
$sid=[Security.Principal.WindowsIdentity]::GetCurrent().User.Value
$task=Get-ScheduledTask -TaskName "MetroStart81-Input-$sid" -TaskPath '\'
$shortcut=Join-Path ([Environment]::GetFolderPath('Startup')) 'MetroStart81.Native.lnk'
if(Test-Path -LiteralPath $shortcut){throw 'Legacy shortcut still present. Run Startup.ps1 Enable.'}
$ui=Get-ScheduledTask -TaskName "MetroStart81-Start-$sid" -TaskPath '\'
if(!$ui.Settings.Enabled -or $ui.Actions.Count -ne 1 -or $ui.Actions[0].Execute -ne $exe -or $ui.Actions[0].Arguments -ne '/resident'){throw 'UI task target mismatch'}
if($ui.Principal.RunLevel -ne 'Limited' -or $ui.Principal.LogonType -ne 'Interactive'){throw 'UI must run without elevation'}
if($ui.Triggers.Count -ne 1 -or !$ui.Triggers[0].Enabled -or $ui.Triggers[0].CimClass.CimClassName -ne 'MSFT_TaskLogonTrigger' -or $ui.Triggers[0].UserId -ne [Security.Principal.WindowsIdentity]::GetCurrent().Name){throw 'Invalid UI logon trigger'}
if($task.Actions.Count -ne 1 -or $task.Actions[0].Execute -ne $helper -or $task.Actions[0].Arguments -ne ('/client "'+$exe+'"')){throw 'Task target mismatch'}
if($task.Triggers.Count -ne 1 -or !$task.Triggers[0].Enabled -or $task.Triggers[0].CimClass.CimClassName -ne 'MSFT_TaskLogonTrigger'){throw 'Missing logon trigger'}
if($task.Triggers[0].UserId -ne [Security.Principal.WindowsIdentity]::GetCurrent().Name){throw 'Wrong logon user'}
if($task.Principal.RunLevel -ne 'Highest' -or $task.Principal.LogonType -ne 'Interactive'){throw 'Task principal mismatch'}
if((Get-FileHash -LiteralPath $helper).Hash -ne (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'bin\MetroInput.exe')).Hash){throw 'Installed helper differs from build'}
if($task.State -ne 'Running'){throw 'Input task is not running'}
$result=(Start-Process $exe /input-status -WindowStyle Hidden -PassThru -Wait).ExitCode
if($result -ne 0){throw "Helper disconnected (status $result)"}
'Limited UI and elevated input logon tasks OK'
'Installed helper hash matches build'
'Interactive elevated helper connected to normal MetroStart'

