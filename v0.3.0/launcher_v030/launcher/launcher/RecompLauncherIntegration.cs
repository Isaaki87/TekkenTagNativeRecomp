// SPDX-License-Identifier: GPL-3.0-or-later
// CIERRE v0.2.0 F1: adaptación al launcher de cand8 de la integración RecompLauncher de OPERACIÓN INTEGRACIÓN F1
// (GitHub/TekkenTagNativeRecomp/launcher/src/RecompLauncherIntegration.cs, SHA 96ce6f0a…). Cambios: tarjeta inicial = tarjeta vacia local (como v0.1.0)
// verificada (como el modo independiente de cand8), opciones de cand8 (modos de escalado, 11 salidas, progresivo, FXAA), Disc.Verify de cand8.
using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;
using System.Threading;

namespace PunoLauncher {
 public static class RecompLauncherIntegration {
  public static bool IsHeadless(string[] args) { return args.Contains("--rl-prepare") || args.Contains("--rl-play"); }
  public static bool Managed { get { return !String.IsNullOrWhiteSpace(Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA")); } }
  public static string DataRoot(string fallback) {
   var data=Environment.GetEnvironmentVariable("RECOMPLAUNCHER_DATA");
   if(String.IsNullOrWhiteSpace(data))return fallback;
   if(!Path.IsPathRooted(data))throw new ArgumentException("RECOMPLAUNCHER_DATA must be an absolute path.");
   Files.NoLinks(data);return Path.GetFullPath(data);
  }
  public static Dictionary<string,string> Parse(string[] args) {
   var values=new Dictionary<string,string>(StringComparer.Ordinal);
   for(int i=0;i<args.Length;i++) {
    var arg=args[i];if(arg=="--rl-play"||arg=="--rl-prepare")continue;
    int eq=arg.IndexOf('=');var key=eq<0?arg:arg.Substring(0,eq);
    if(!new[]{"--game","--data-root","--rl-quality","--rl-backend","--rl-aspect","--rl-mode","--rl-output-res"}.Contains(key))throw new ArgumentException("Unknown integration option: "+key);
    var value=eq<0?(++i<args.Length?args[i]:null):arg.Substring(eq+1);
    if(String.IsNullOrWhiteSpace(value)||value.StartsWith("--")||values.ContainsKey(key))throw new ArgumentException("Missing or duplicate option: "+key);
    values.Add(key,value);
   }
   if(args.Count(x=>x=="--rl-play"||x=="--rl-prepare")!=1)throw new ArgumentException("Choose exactly one integration mode.");
   return values;
  }
  public static void ApplyOptions(Settings config,Dictionary<string,string> options) {
   foreach(var p in options) {
    switch(p.Key) {
     case "--rl-quality":var q=Array.IndexOf(new[]{"saving","balanced","high"},p.Value);if(q<0)throw new ArgumentException("Unknown quality.");config.Quality=Settings.Qualities[q];break;
     case "--rl-backend":if(!new[]{"vulkan","d3d12","d3d11"}.Contains(p.Value))throw new ArgumentException("Unknown graphics API.");config.Backend=p.Value;break;
     case "--rl-aspect":if(!new[]{"4:3","16:9"}.Contains(p.Value))throw new ArgumentException("Unknown aspect ratio.");config.Aspect=p.Value;break;
     case "--rl-mode":if(!new[]{"borderless","window"}.Contains(p.Value))throw new ArgumentException("Unknown window mode.");config.Mode=p.Value;break;
     case "--rl-output-res":if(!Settings.OutputResolutions.Contains(p.Value))throw new ArgumentException("Unknown output resolution.");config.OutputRes=p.Value;break;
    }
   }
  }
  public static Store Open(string root,string workspace) {
   Files.NoLinks(root);foreach(var name in new[]{"Logs","GameLogs","Installation","Saves"})Files.NoLinks(Path.Combine(root,name));
   var store=new Store(root);
   if(store.ConfigBlocked)throw new InvalidDataException("Settings could not be read; the existing file was preserved.");
   // Rebase runtime paths after a library move or a restore. Never copy old data.
   store.Config.EngineDirectory=Path.Combine(workspace,"bin");
   IronMenu.Import(store);store.Config.InstallName="Installation";store.Config.Install=Files.Child(root,store.Config.InstallName);
   return store;
  }
  // Same initial card as the independent launcher: an empty card (0xFF) created locally and formatted by the game, never over an existing file.
  public static string InitialCard(string path,string workspace) { return Cards.CreateEmpty(path); }
  public static string CardPath(Store store,string workspace) {
   var name=String.IsNullOrEmpty(store.Config.Card)?(File.Exists(Files.Child(store.Root,"Saves/TP2.ps2"))&&!File.Exists(Files.Child(store.Root,"Saves/Card1.ps2"))?"TP2.ps2":"Card1.ps2"):Path.GetFileName(store.Config.Card);
   if(String.IsNullOrEmpty(name)||!name.EndsWith(".ps2",StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("Invalid memory card name.");
   var path=Files.Child(store.Root,"Saves/"+name);Files.NoLinks(Path.GetDirectoryName(path));
   if(File.Exists(path)) {
    if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)throw new IOException("Memory card links are not supported.");
    Service.CheckCard(path);
   } else if(!String.IsNullOrEmpty(store.Config.Card))throw new FileNotFoundException("The selected memory card is missing. Restore your saves before playing.");
   else InitialCard(path,workspace);
   return path;
  }
  public static void Prepare(Store store,string workspace,string game,Action<string> output) {
   var engine=Catalog.Get(store.Config.Engine);var bin=store.Config.EngineDirectory;
   var service=new Service(store);var ready=Path.Combine(store.Root,"recomplauncher-ready-v1");
   if(String.IsNullOrEmpty(game)) {
    var old=service.ReadInstall();
    var elf=Files.Child(store.Config.Install,"resources/game.elf");
    if(old.IsoHash!=Catalog.IsoHash||old.ElfHash!=Catalog.ElfHash||Files.Hash(elf)!=Catalog.ElfHash)throw new InvalidDataException("Prepared content is not current.");
    using(var disc=new Disc(old.IsoPath))disc.Verify(null,CancellationToken.None);
    if(!Builder.Ready(engine,bin,store.Config.EngineExe))Builder.Build(store,workspace,engine,store.Config.EngineExe,old.IsoPath,v=>output("progress "+(v/100.0).ToString("0.00",System.Globalization.CultureInfo.InvariantCulture)+" Building the engine"),CancellationToken.None);
    File.WriteAllText(ready,"ttt-slus20001-v2-1");output("progress 1 Already built");return;
   }
   try {using(var disc=new Disc(game))disc.Verify(null,CancellationToken.None);}
   catch(InvalidDataException ex){output("wrong-input game "+ex.Message);throw;}
   catch(EndOfStreamException ex){output("wrong-input game "+ex.Message);throw;}
   if(File.Exists(ready))File.Delete(ready);
   output("progress 0 Checking your disc");
   service.PrepareAll(game,store.Config.Install,workspace,(v,b)=>output("progress "+(b?0.1+v*0.009:v*0.001).ToString("0.00",System.Globalization.CultureInfo.InvariantCulture)+(b?" Building the engine":" Verifying disc")),CancellationToken.None);
   File.WriteAllText(ready,"ttt-slus20001-v2-1");output("progress 1 Ready");
  }
  public static int Run(string[] args,string workspace,string root) {
   Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),new UTF8Encoding(false)){AutoFlush=true});
   Console.SetError(new StreamWriter(Console.OpenStandardError(),new UTF8Encoding(false)){AutoFlush=true});
   try {
    var options=Parse(args);var store=Open(root,workspace);ApplyOptions(store.Config,options);store.Config.Validate();
    string game;options.TryGetValue("--game",out game);
    if(args.Contains("--rl-prepare")){Prepare(store,workspace,game,Console.WriteLine);return 0;}
    var service=new Service(store);var installed=service.ReadInstall();
    if(!String.IsNullOrEmpty(game))installed.IsoPath=Path.GetFullPath(game);
    using(var disc=new Disc(installed.IsoPath))disc.Verify(null,CancellationToken.None);
    installed.IsoLength=new FileInfo(installed.IsoPath).Length;installed.IsoWriteTicks=File.GetLastWriteTimeUtc(installed.IsoPath).Ticks;
    Json.Write(Path.Combine(store.Config.Install,"installation-v1.json"),installed);
    store.Config.Card=CardPath(store,workspace);store.Save();
    for(;;){   // "Reiniciar juego" repite aqui; "Volver al launcher" devuelve el control a RecompLauncher
     var child=service.Launch(workspace).GetAwaiter().GetResult();
     child.WaitForExit();if(child.Monitor!=null)child.Monitor.GetAwaiter().GetResult();IronMenu.Import(store);
     if(child.ExitCode==IronMenu.Restart)continue;int code=child.ExitCode==IronMenu.BackToLauncher?0:child.ExitCode;Console.WriteLine("exit "+code);return code;
    }
   } catch(Exception ex) {
    try {Directory.CreateDirectory(root);File.AppendAllText(Path.Combine(root,"integration-error.log"),DateTime.UtcNow.ToString("o")+" "+ex+Environment.NewLine);}catch{}
    Console.Error.WriteLine(ex.Message);return 1;
   }
  }
 }
}
