param([string]$Output = "$PSScriptRoot\build",[switch]$Prueba)
$iu="$PSScriptRoot\..\..\ironupdater"; $def=if($Prueba){'/define:IRONUPDATER_TEST'}else{'/define:PUBLICO'}   # -Prueba: solo laboratorio (servidor local)
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $Output | Out-Null
Start-Transcript -Path (Join-Path $Output 'build.log') -Append
try {
 $fw="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
 $csc=Join-Path $fw 'csc.exe'
 $refs=@('System.dll','System.Core.dll','System.Runtime.Serialization.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll','System.Xaml.dll','System.Xml.dll','System.Windows.Forms.dll','System.Drawing.dll') | ForEach-Object { '/r:'+(Join-Path $fw $_) }
 $refs+= @('WindowsBase.dll','PresentationCore.dll','PresentationFramework.dll') | ForEach-Object { '/r:'+(Join-Path "$fw\WPF" $_) }
 & $csc /nologo /target:winexe $def /platform:x64 /optimize+ /utf8output /codepage:65001 "/out:$Output\Launcher.exe" "/win32manifest:$PSScriptRoot\app.manifest" "/resource:$PSScriptRoot\engines.json,engines.json" "/resource:$PSScriptRoot\TT.ico,TT.ico" "/resource:$iu\product.json,product.json" "/win32icon:$PSScriptRoot\TT.ico" @refs "$PSScriptRoot\Core.cs" "$PSScriptRoot\Builder.cs" "$PSScriptRoot\Devices.cs" "$PSScriptRoot\Modules.cs" "$PSScriptRoot\RecompLauncherIntegration.cs" "$PSScriptRoot\IronMenu.cs" "$PSScriptRoot\UI.cs" "$PSScriptRoot\Tests.cs" "$PSScriptRoot\Updating.cs" "$iu\Core.cs" "$iu\Texts.cs" "$PSScriptRoot\Rc2Tests.cs" "$PSScriptRoot\RenderTests.cs"
 if($LASTEXITCODE -ne 0){throw 'La compilación ha fallado.'}
 Copy-Item -LiteralPath "$PSScriptRoot\Launcher.exe.config" -Destination "$Output\Launcher.exe.config"
 Get-FileHash -LiteralPath "$Output\Launcher.exe" -Algorithm SHA256 | Format-List
} finally { Stop-Transcript }
