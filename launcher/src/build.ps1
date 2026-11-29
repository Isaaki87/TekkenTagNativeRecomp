param([string]$Output = "$PSScriptRoot\build")
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path $Output | Out-Null
Start-Transcript -Path (Join-Path $Output 'build.log') -Append
try {
 $fw="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
 $csc=Join-Path $fw 'csc.exe'
 $refs=@('System.dll','System.Core.dll','System.Runtime.Serialization.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll','System.Xaml.dll','System.Windows.Forms.dll') | ForEach-Object { '/r:'+(Join-Path $fw $_) }
 $refs+= @('WindowsBase.dll','PresentationCore.dll','PresentationFramework.dll') | ForEach-Object { '/r:'+(Join-Path "$fw\WPF" $_) }
 & $csc /nologo /target:winexe /platform:x64 /optimize+ /utf8output /codepage:65001 "/out:$Output\TekkenTagNativeRecomp.exe" "/win32manifest:$PSScriptRoot\app.manifest" "/resource:$PSScriptRoot\engines.json,engines.json" "/resource:$PSScriptRoot\TT.ico,TT.ico" "/win32icon:$PSScriptRoot\TT.ico" @refs "$PSScriptRoot\Core.cs" "$PSScriptRoot\UI.cs" "$PSScriptRoot\Tests.cs" "$PSScriptRoot\LauncherTests.cs"
 if($LASTEXITCODE -ne 0){throw 'La compilación ha fallado.'}
 Copy-Item -LiteralPath "$PSScriptRoot\Launcher.exe.config" -Destination "$Output\TekkenTagNativeRecomp.exe.config"
 Get-FileHash -LiteralPath "$Output\TekkenTagNativeRecomp.exe" -Algorithm SHA256 | Format-List
} finally { Stop-Transcript }
