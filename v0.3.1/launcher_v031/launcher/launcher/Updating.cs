using System;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace PunoLauncher {
 // Union entre el launcher y IronUpdater (carpeta ironupdater, reutilizable): el launcher consulta y pregunta; quien descarga e instala es IronUpdater.exe.
 public static class Updating {
  public static readonly IronUpdater.Product Official=IronUpdater.Product.Load();
  public static IronUpdater.Installation At(string workspace){return new IronUpdater.Installation(Official,workspace);}
  public static IronUpdater.SemVersion Current{get{return IronUpdater.SemVersion.Parse(Product.Version);}}
  public static IronUpdater.Release Check(){return IronUpdater.Catalog.Check(Official,Current,System.Threading.CancellationToken.None);}
  // Lo ejecuta IronUpdater nada mas instalar: si este launcher no reconoce sus motores o sus textos, la actualizacion se deshace. No escribe nada.
  public static int SelfCheck(string workspace){try{
    foreach(var e in Catalog.Engines)foreach(var f in e.Files)if(Files.Hash(Path.Combine(workspace,"bin",f.Key))!=f.Value)return 2;
    foreach(var l in Localizer.Languages)new Localizer(l.Code);return At(workspace).Installed().Text==Product.Version?0:3;}catch{return 1;}}
  public static void Start(string workspace,string root,string language,string option){
   var at=At(workspace);var exe=Path.Combine(at.Work,"run",Official.Updater);if(option!="--recover"||!File.Exists(exe))exe=Path.Combine(at.Root,Official.Updater);
   Process.Start(new ProcessStartInfo(exe,option+" --target "+Service.Quote(at.Root)+" --lang "+(language=="es"?"es":"en")+" --wait "+Process.GetCurrentProcess().Id+" -- --data-root "+Service.Quote(root)){UseShellExecute=false,WorkingDirectory=at.Root}).Dispose();}
  // Al abrir: 0 seguir; 1 hay un actualizador trabajando; 2 quedo algo a medias y se ha llamado a IronUpdater para deshacerlo.
  public static int Startup(string workspace,string root,string language,string[] args){
   var at=At(workspace);int i=Array.IndexOf(args,"--ironupdater-done"),pid;if(i>=0&&i+1<args.Length&&int.TryParse(args[i+1],out pid))try{using(var p=Process.GetProcessById(pid))if(p.ProcessName=="IronUpdater")p.WaitForExit(10000);}catch(ArgumentException){}catch(InvalidOperationException){}
   if(at.Busy())return 1;if(at.Pending){if(!RecompLauncherIntegration.IsHeadless(args))Start(workspace,root,language,"--recover");return 2;}at.Clean();return 0;}
 }
}
