param([string]$Output="$PSScriptRoot\build",[switch]$Prueba)
$ErrorActionPreference='Stop';New-Item -ItemType Directory -Force -Path $Output|Out-Null
$fw="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
$r=@('System.dll','System.Core.dll','System.Runtime.Serialization.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll','System.Xaml.dll','System.Xml.dll','WPF\WindowsBase.dll','WPF\PresentationCore.dll','WPF\PresentationFramework.dll','WPF\UIAutomationProvider.dll','WPF\UIAutomationTypes.dll')|%{'/r:'+(Join-Path $fw $_)}
$c=@('/nologo','/platform:x64','/optimize+','/utf8output','/codepage:65001','/warnaserror+',"/resource:$PSScriptRoot\product.json,product.json","/resource:$PSScriptRoot\icon.ico,icon.ico","/win32icon:$PSScriptRoot\icon.ico","/win32manifest:$PSScriptRoot\app.manifest")+$r
& "$fw\csc.exe" /target:winexe @c "/out:$Output\IronUpdater.exe" "$PSScriptRoot\Core.cs" "$PSScriptRoot\App.cs" "$PSScriptRoot\Texts.cs"; if($LASTEXITCODE){throw 'IronUpdater'}
if($Prueba){ # solo laboratorio: los mismos fuentes, con el servidor local permitido
 & "$fw\csc.exe" /target:winexe /define:IRONUPDATER_TEST @c "/out:$Output\prueba\IronUpdater.exe" "$PSScriptRoot\Core.cs" "$PSScriptRoot\App.cs" "$PSScriptRoot\Texts.cs"; if($LASTEXITCODE){throw 'prueba'}
 & "$fw\csc.exe" /target:exe /define:IRONUPDATER_TEST /main:IronUpdater.Tests @c "/out:$Output\prueba\Pruebas.exe" "$PSScriptRoot\Core.cs" "$PSScriptRoot\App.cs" "$PSScriptRoot\Texts.cs" "$PSScriptRoot\Tests.cs"; if($LASTEXITCODE){throw 'pruebas'}
}
