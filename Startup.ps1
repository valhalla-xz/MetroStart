param([Parameter(Mandatory)][ValidateSet("Enable","Disable")] [string]$Mode, [switch]$WithInput, [switch]$Interactive)
$ErrorActionPreference = "Stop"
if($Interactive){
    Add-Type -AssemblyName System.Windows.Forms
    try {
        & $PSCommandPath -Mode $Mode -WithInput:$WithInput
        $message=if($Mode -eq 'Enable'){'Startup enabled. Sign out and back in to apply all changes.'}else{'Startup disabled. Exit MetroStart before uninstalling.'}
        if((Get-UICulture).TwoLetterISOLanguageName -eq 'ja'){
            $message=if($Mode -eq 'Enable'){'自動起動を設定しました。次のサインインからすべての変更が反映されます。'}else{'自動起動を解除しました。削除する前に MetroStart を終了してください。'}
        }
        [System.Windows.Forms.MessageBox]::Show($message,'MetroStart setup') | Out-Null
    } catch {
        [System.Windows.Forms.MessageBox]::Show($_.Exception.Message,'MetroStart setup failed') | Out-Null
        exit 1
    }
    return
}
$path = Join-Path ([Environment]::GetFolderPath("Startup")) "MetroStart81.Native.lnk"
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($path)
$exe = Join-Path $PSScriptRoot "MetroStart.exe"
if ((Test-Path -LiteralPath $path) -and $link.TargetPath -ne $exe) {
    throw "The startup shortcut belongs to a different installation."
}
$identity=[Security.Principal.WindowsIdentity]::GetCurrent()
$sid=$identity.User.Value
$name="MetroStart81-Start-$sid"
$existing=Get-ScheduledTask -TaskPath '\' -TaskName $name -ErrorAction SilentlyContinue
if($existing -and ($existing.Actions.Count -ne 1 -or $existing.Actions[0].Execute -ne $exe -or $existing.Actions[0].Arguments -ne '/resident')){
    throw 'The logon task belongs to another installation.'
}
$installed=Test-Path -LiteralPath (Join-Path $env:ProgramFiles 'MetroStart81\MetroInput.exe')
if($WithInput -or ($Mode -eq 'Disable' -and $installed)){
    $options=@{}
    if(!([Security.Principal.WindowsPrincipal]::new($identity)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)){
        $options.Verb='RunAs'
    }
    $arguments='-NoProfile -File "'+(Join-Path $PSScriptRoot 'InputSetup.ps1')+'" -Mode '+$Mode+' -UserSid '+$sid
    if($Mode -eq 'Enable'){
        if(!(Test-Path -LiteralPath $exe)){throw 'Build MetroStart.exe first'}
        $hash=(Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'bin\MetroInput.exe')).Hash
        $arguments+=' -ExpectedHash '+$hash
    }
    $setup=Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -ArgumentList $arguments -WindowStyle Hidden @options -PassThru -Wait
    if($setup.ExitCode -ne 0){throw "Input setup failed: $($setup.ExitCode)"}
}
if ($Mode -eq "Enable") {
    if (!(Test-Path -LiteralPath $exe)) { throw "Build MetroStart.exe first." }
    $action=New-ScheduledTaskAction -Execute $exe -Argument '/resident' -WorkingDirectory $PSScriptRoot
    $principal=New-ScheduledTaskPrincipal -UserId $identity.Name -LogonType Interactive -RunLevel Limited
    $trigger=New-ScheduledTaskTrigger -AtLogOn -User $identity.Name
    $settings=New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit ([TimeSpan]::Zero) -MultipleInstances IgnoreNew
    Register-ScheduledTask -TaskPath '\' -TaskName $name -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Force:([bool]$existing) | Out-Null
    $ui=Get-ScheduledTask -TaskPath '\' -TaskName $name
    if(!$ui.Settings.Enabled -or $ui.Principal.RunLevel -ne 'Limited' -or !$ui.Triggers[0].Enabled -or $ui.Actions[0].Execute -ne $exe){
        throw 'Failed to verify UI logon task. Existing shortcut retained.'
    }
    Start-ScheduledTask -InputObject $ui
} elseif ($existing) {
    Unregister-ScheduledTask -TaskPath '\' -TaskName $name -Confirm:$false
}
if (Test-Path -LiteralPath $path) {
    Remove-Item -LiteralPath $path
}


