from pathlib import Path
import hashlib, subprocess, zipfile, sys
from xml.sax.saxutils import quoteattr
# Package the tested 0.1.0 runtime with the updated setup scripts.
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
<Product Id="*" Name="MetroStart" Manufacturer="valhalla-xz" Version="0.1.1" Language="1033" UpgradeCode="1F395F22-9C65-4D15-9781-AA1A5613E047">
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
    src = (root if path.suffix in ('.ps1','.md') or path.name == 'LICENSE' else payload) / path
    key = 'Item' + hashlib.sha256(path.as_posix().encode()).hexdigest()[:16]
    doc.append(f'<Component Id="{key}" Directory="{folder}" Guid="*" Win64="yes"><File Id="File{i}" Source={quoteattr(str(src))} KeyPath="yes"/></Component>')
doc.append(f'''</Feature><UIRef Id="WixUI_Minimal"/><WixVariable Id="WixUILicenseRtf" Value={quoteattr(str(rtf))}/>
</Product></Wix>''')
(out/'setup.wxs').write_text('\n'.join(doc), encoding='utf-8')
subprocess.run([tools/'candle.exe','-arch','x64','setup.wxs'], cwd=out,check=True)
subprocess.run([tools/'light.exe','-ext','WixUIExtension','-sval','setup.wixobj','-out','MetroStart-v0.1.1-win-x64.msi'], cwd=out,check=True)
