from pathlib import Path
import hashlib, subprocess, zipfile, sys
from xml.sax.saxutils import quoteattr
# The prior archive supplies dependency notices and a file manifest only.
root = Path(__file__).resolve().parent
out = root / "bin"
out.mkdir(exist_ok=True)
runtime, wix = map(lambda s: Path(s).resolve(), sys.argv[1:])
def unpack(src, dest, digest):
    if hashlib.sha256(src.read_bytes()).hexdigest() != digest:
        raise ValueError("Unexpected archive: " + str(src))
    with zipfile.ZipFile(src) as z:
        z.extractall(dest)
        return [Path(n) for n in z.namelist() if not n.endswith('/')]
tools = out / "wix314"
payload = out / "msi-runtime"
unpack(wix, tools, "6ac824e1642d6f7277d0ed7ea09411a508f6116ba6fae0aa5f2c7daa2ff43d31")
files = unpack(runtime, payload, "51c0c4ba831ae550ce1f5f4d55fffb441b4be1a072ac2848851cb1b872417e22")
rtf = out / "license.rtf"
rtf.write_text(r"{\rtf1\ansi " + (root / "LICENSE").read_text().replace("\n", "\\par\n") + "}", encoding="ascii")
doc = [r'''<Wix xmlns="http://schemas.microsoft.com/wix/2006/wi">
<Product Id="*" Name="MetroStart" Manufacturer="valhalla-xz" Version="0.1.3" Language="1033" UpgradeCode="1F395F22-9C65-4D15-9781-AA1A5613E047">
<Package InstallerVersion="500" Compressed="yes" InstallScope="perUser" InstallPrivileges="limited" Platform="x64"/>
<MajorUpgrade DowngradeErrorMessage="A newer MetroStart version is installed."/>
<MediaTemplate EmbedCab="yes"/>
<Condition Message="64-bit Windows is required.">Installed OR VersionNT64</Condition>
<Directory Id="TARGETDIR" Name="SourceDir">
<Directory Id="LocalAppDataFolder"><Directory Id="Programs" Name="Programs"><Directory Id="INSTALLDIR" Name="MetroStart">
<Directory Id="ToolsDir" Name="bin"/><Directory Id="NoticesDir" Name="licenses"/>
</Directory></Directory></Directory>
<Directory Id="ProgramMenuFolder"><Directory Id="Menu" Name="MetroStart"/></Directory>
</Directory>
<DirectoryRef Id="Menu"><Component Id="Links" Guid="A3726AC5-0763-41DA-8C35-54311AA2B887" Win64="yes">
<Shortcut Id="Launch" Name="MetroStart" Target="[INSTALLDIR]MetroStart.exe" WorkingDirectory="INSTALLDIR"/>
<Shortcut Id="Integrate" Name="MetroStart - Enable Windows key" Target="[INSTALLDIR]MetroStart.exe" Arguments="/integrate" WorkingDirectory="INSTALLDIR"/>
<Shortcut Id="Exit" Name="MetroStart - Exit" Target="[INSTALLDIR]MetroStart.exe" Arguments="/exit" WorkingDirectory="INSTALLDIR"/>
<RemoveFolder Id="RemoveMenu" On="uninstall"/>
<RegistryValue Root="HKCU" Key="Software\valhalla-xz\MetroStart" Name="Installed" Type="integer" Value="1" KeyPath="yes"/>''']
for key, title, args in [('Auto','Enable startup','Enable'),('Helper','Enable startup with input helper','Enable -WithInput'),('Disable','Disable startup','Disable')]:
    doc.append(f'''<Shortcut Id="{key}" Name="MetroStart - {title}" Target="[System64Folder]WindowsPowerShell\\v1.0\\powershell.exe" Arguments="-NoProfile -File &quot;[INSTALLDIR]Startup.ps1&quot; {args} -Interactive" WorkingDirectory="INSTALLDIR"/>''')
doc.append('</Component></DirectoryRef><Feature Id="Main" Title="MetroStart" Level="1"><ComponentRef Id="Links"/>')
for i, path in enumerate(sorted(files)):
    folder = {'.':'INSTALLDIR','licenses':'NoticesDir','bin':'ToolsDir'}[str(path.parent)]
    src = (payload if folder == 'NoticesDir' else root) / path
    if path.suffix.lower() == '.dll' and src.read_bytes() != (payload / path).read_bytes():
        raise ValueError("Review third-party notices for " + path.name)
    key = 'Item' + hashlib.sha256(path.as_posix().encode()).hexdigest()[:16]
    doc.append(f'<Component Id="{key}" Directory="{folder}" Guid="*" Win64="yes"><File Id="File{i}" Source={quoteattr(str(src))} KeyPath="yes"/></Component>')
doc.append(fr'''</Feature><UIRef Id="WixUI_Minimal"/>
<Property Id="WIXUI_EXITDIALOGOPTIONALCHECKBOXTEXT" Value="Enable startup with input helper"/>
<CustomAction Id="EnableHelper" Directory="INSTALLDIR"
 ExeCommand="&quot;[System64Folder]WindowsPowerShell\v1.0\powershell.exe&quot; -NoProfile -File &quot;[INSTALLDIR]Startup.ps1&quot; Enable -WithInput -Interactive"
 Execute="immediate" Impersonate="yes" Return="asyncNoWait"/>
<UI><Publish Dialog="ExitDialog" Control="Finish" Event="DoAction" Value="EnableHelper" Order="1">WIXUI_EXITDIALOGOPTIONALCHECKBOX = 1 AND NOT Installed</Publish></UI><WixVariable Id="WixUILicenseRtf" Value={quoteattr(str(rtf))}/>
</Product></Wix>''')
for locale in ('en-us', 'ja-jp'):
    source = '\n'.join(doc)
    if locale == 'ja-jp':
        source = source.replace('Language="1033"', 'Language="1041" Codepage="932"')
        source = source.replace('InstallerVersion="500"', 'InstallerVersion="500" SummaryCodepage="932"')
        source = source.replace('Value="Enable startup with input helper"', 'Value="入力補助 EXE と一緒に自動起動する（UAC 確認あり）"')
        for en, ja in [('Enable startup with input helper','入力補助 EXE と一緒に自動起動'),('Enable startup','自動起動を有効化'),('Disable startup','自動起動を解除'),('Enable Windows key','Windows キーを有効化'),('Exit','終了')]:
            source = source.replace('Name="MetroStart - '+en+'"', 'Name="MetroStart - '+ja+'"')
    (out/'setup.wxs').write_text(source, encoding='utf-8')
    subprocess.run([tools/'candle.exe','-arch','x64','setup.wxs'], cwd=out,check=True)
    subprocess.run([tools/'light.exe','-ext','WixUIExtension','-cultures:'+locale,'-sval','setup.wixobj','-out',f'MetroStart-v0.1.3-win-x64-{locale}.msi'], cwd=out,check=True)
