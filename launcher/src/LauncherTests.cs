using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Threading;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace TekkenTagNativeRecomp.Launcher {
 // Offline checks run from the extracted package: --launcher-tests, --render-tests and --ui-play-smoke.
 public static class LauncherTests {
  static List<string> pass=new List<string>();static void Check(bool b,string n){if(!b)throw new Exception("LAUNCHER TEST FAIL: "+n);pass.Add(n);}static void Reject(Action a,string n){bool bad=false;try{a();}catch{bad=true;}Check(bad,n);}
  public static readonly string[] Forbidden={"RC1","RC2","PRIVATE","PRIVAD","Technical Preview","TP2","diagnóstic","diagnostic","backup","copia de seguridad","copias de seguridad","update","actualiz","GRAN TURISMO","ACABADO","candidat"};
  public static int Run(string root,string workspace){Directory.CreateDirectory(root);try{
   var en=Json.Read<Dictionary<string,string>>(Path.Combine(workspace,"locales/en.json"));var es=Json.Read<Dictionary<string,string>>(Path.Combine(workspace,"locales/es.json"));Check(en.Keys.OrderBy(x=>x).SequenceEqual(es.Keys.OrderBy(x=>x)),"locale_key_parity");Check(en.All(x=>!String.IsNullOrWhiteSpace(x.Value))&&es.All(x=>!String.IsNullOrWhiteSpace(x.Value)),"no_empty_translations");
   foreach(var w in Forbidden){var word=w;Check(!en.Values.Concat(es.Values).Any(v=>v.IndexOf(word,StringComparison.OrdinalIgnoreCase)>=0),"no_locale_text_"+word.Replace(' ','_'));}
   Check(!File.Exists(Path.Combine(workspace,"update-config.json")),"no_updater_config_in_package");
   Check(File.Exists(Path.Combine(workspace,"bin",Catalog.EngineExe))&&!File.Exists(Path.Combine(workspace,"bin","TekkenTag.exe")),"renamed_engine_present_old_name_absent");
   var store=new Store(Path.Combine(root,"settings"));var original=Readiness.Clone(store.Config);
   Check(original.Backend=="vulkan"&&original.Scale==1&&original.Aspect=="4:3"&&original.Mode=="borderless"&&original.Output=="auto"&&original.PadNavigation,"defaults_vulkan_x1_4x3");
   var draft=Readiness.Clone(store.Config);draft.Backend="d3d12";draft.Output="1280x720";draft.Scale=3;draft.Aspect="16:9";draft.Mode="window";draft.Language="es";draft.PadNavigation=false;Check(store.Config.Scale==original.Scale&&store.Config.Backend==original.Backend,"options_draft_does_not_mutate_live_settings");store.Config=draft;store.Save();
   var reload=new Store(store.Root).Config;Check(reload.Backend=="d3d12"&&reload.Output=="1280x720"&&reload.Scale==3&&reload.Aspect=="16:9"&&reload.Mode=="window"&&reload.Language=="es"&&!reload.PadNavigation,"all_options_persist");
   for(int i=0;i<5;i++)store.Save();Check(Directory.GetFiles(store.Root,"settings-v1.json*").Length<=2,"settings_backup_bounded");
   store.Config.Install=Path.Combine(store.Root,"Installation");store.Config.EngineDirectory=Path.Combine(workspace,"bin");Check(Readiness.Inspect(store,workspace)==GameStatus.Uncompiled,"state_no_iso");Directory.CreateDirectory(store.Config.Install);File.WriteAllText(Path.Combine(store.Config.Install,"partial.txt"),"retain");Check(Readiness.Inspect(store,workspace)==GameStatus.Incomplete,"state_incomplete");
   var iso=Environment.GetEnvironmentVariable("TTNR_TEST_ISO");if(!String.IsNullOrEmpty(iso)){
    var fake=Path.Combine(root,"truncated-copy.iso");using(var src=File.OpenRead(iso))using(var dst=File.Create(fake)){var b=new byte[4<<20];int n=src.Read(b,0,b.Length);dst.Write(b,0,n);}
    var target=Path.Combine(root,"reject-target");Reject(()=>new Service(store).Prepare(fake,target,null,CancellationToken.None),"reject_incompatible_truncated_iso");Check(!File.Exists(Path.Combine(target,"resources","game.elf")),"rejected_iso_leaves_no_resources");File.Delete(fake);
    store.Config.InstallName="Installation-1234abcd";var install=Path.Combine(store.Root,store.Config.InstallName);new Service(store).Prepare(iso,install,null,CancellationToken.None);Check(Readiness.Inspect(store,workspace)==GameStatus.Ready,"state_ready_requires_real_ISO_ELF_and_engine");
    var marker=Path.Combine(install,"installation-v1.json");var meta=Json.Read<Installation>(marker);meta.State="Preparing";Json.Write(marker,meta);Check(Readiness.Inspect(store,workspace)==GameStatus.Incomplete,"preparing_marker_is_not_ready");meta.State="ResourcesReady";meta.ContentAbi="wrong";Json.Write(marker,meta);Check(Readiness.Inspect(store,workspace)==GameStatus.Incompatible,"state_incompatible_abi");meta.ContentAbi="ttt-slus20001-v2-1";var originalIso=meta.IsoPath;meta.IsoPath=Path.Combine(root,"does-not-exist.iso");Json.Write(marker,meta);Check(Readiness.Inspect(store,workspace)==GameStatus.Recoverable,"missing_ISO_recoverable");meta.IsoPath=originalIso;Json.Write(marker,meta);
    var elf=Path.Combine(install,"resources/game.elf");var bytes=File.ReadAllBytes(elf);using(var f=new FileStream(elf,FileMode.Open,FileAccess.Write))f.WriteByte(0);Check(Readiness.Inspect(store,workspace)==GameStatus.Incomplete,"corrupt_ELF_not_ready");Reject(()=>new Service(store).Prepare(iso,install,null,CancellationToken.None),"corrupt_resources_not_overwritten");File.WriteAllBytes(elf,bytes);meta.State="ResourcesReady";Json.Write(marker,meta);Check(Readiness.Inspect(store,workspace)==GameStatus.Ready,"restored_ready");
    var invalid=Path.Combine(root,"invalid-engine");Directory.CreateDirectory(invalid);File.WriteAllText(Path.Combine(invalid,Catalog.EngineExe),"not an executable; integrity negative fixture only");store.Config.EngineDirectory=invalid;Check(Readiness.Inspect(store,workspace)==GameStatus.Incompatible,"existence_of_engine_file_is_insufficient");store.Config.EngineDirectory=Path.Combine(workspace,"bin");
   }else pass.Add("SKIPPED_real_ISO_not_provided");
   Json.Write(Path.Combine(root,"launcher-tests.json"),new Tests.Result{Passed=pass.ToArray(),Success=true});return 0;
  }catch(Exception ex){Json.Write(Path.Combine(root,"launcher-tests.json"),new Tests.Result{Passed=pass.ToArray(),Success=false,Error=ex.ToString()});return 1;}}
  public static int PlayAndClose(string root,string workspace){
   Directory.CreateDirectory(root);var store=new Store(root);store.Config.EngineDirectory=Path.Combine(workspace,"bin");store.Config.InstallName="Installation";store.Config.Install=Path.Combine(root,"Installation");store.Config.Scale=1;store.Config.Aspect="4:3";store.Config.Mode="window";store.Config.Output="960x720";store.Config.CloseOnPlay=true;store.Config.Language="en";
   store.Config.Card=Service.EnsureCard(Path.Combine(root,"Saves","Card1.ps2"));if(!File.Exists(Path.Combine(store.Config.Install,"installation-v1.json")))new Service(store).Prepare(Environment.GetEnvironmentVariable("TTNR_TEST_ISO"),store.Config.Install,null,CancellationToken.None);store.Save();
   if(Readiness.Inspect(store,workspace)!=GameStatus.Ready)throw new Exception("Real preparation is not ready");var app=new Application();var shell=new Shell(store,workspace,true);shell.State=GameStatus.Ready;shell.ShowMenu();shell.Window.Loaded+=(s,e)=>shell.Window.Dispatcher.BeginInvoke(new Action(delegate{typeof(Shell).GetMethod("Play",System.Reflection.BindingFlags.NonPublic|System.Reflection.BindingFlags.Instance).Invoke(shell,null);}));return app.Run(shell.Window);
  }
  static IEnumerable<string> Texts(DependencyObject o){
   if(o==null)yield break;var tb=o as TextBlock;if(tb!=null)yield return tb.Text;var cc=o as ContentControl;if(cc!=null&&cc.Content is string)yield return (string)cc.Content;var ic=o as ItemsControl;if(ic!=null)foreach(var x in ic.Items)if(x is string)yield return (string)x;
   foreach(var child in LogicalTreeHelper.GetChildren(o).OfType<DependencyObject>())foreach(var t in Texts(child))yield return t;
  }
  public static int Render(Shell shell,string root){
   Directory.CreateDirectory(root);var rows=new List<string>();var seen=new List<string>();
   foreach(var lang in new[]{"en","es"}){shell.T.Load(lang);shell.Store.Config.Language=lang;
    foreach(var size in new[]{new Size(1040,700),new Size(853,533),new Size(640,440)})foreach(var state in new[]{GameStatus.Uncompiled,GameStatus.Ready}){
     shell.Window.Width=size.Width;shell.Window.Height=size.Height;shell.State=state;shell.ShowMenu();
     if(!shell.MainActions.SequenceEqual(new[]{"play","selectIso","settings","exit"}))throw new Exception("Invalid main actions");
     if(shell.ActionButtons["play"].IsEnabled!=(state==GameStatus.Ready))throw new Exception("PLAY enabled state is wrong");
     if(!shell.ActionButtons["selectIso"].IsEnabled||!shell.ActionButtons["settings"].IsEnabled||!shell.ActionButtons["exit"].IsEnabled)throw new Exception("Action disabled");
     var texts=Texts((DependencyObject)shell.Window.Content).ToList();seen.AddRange(texts);if(!texts.Any(t=>t==Shell.VisibleName+" — "+Shell.VisibleVersion))throw new Exception("Visible name/version missing");if(!texts.Any(t=>t==shell.T["legalTitle"]))throw new Exception("Legal copy panel missing");
     Save(shell,Path.Combine(root,"menu-"+lang+"-"+state+"-"+size.Width+"x"+size.Height+".png"),(int)size.Width,(int)size.Height);rows.Add(lang+"-"+state+"-"+size.Width+"x"+size.Height+": 4 actions, play="+(state==GameStatus.Ready));
    }
    foreach(var sec in new[]{"display","controls"})foreach(var size in new[]{new Size(1040,700),new Size(853,533)}){shell.Window.Width=size.Width;shell.Window.Height=size.Height;shell.ShowOptions(sec);var texts=Texts((DependencyObject)shell.Window.Content).ToList();seen.AddRange(texts);Save(shell,Path.Combine(root,"options-"+sec+"-"+lang+"-"+size.Width+"x"+size.Height+".png"),(int)size.Width,1100);rows.Add(lang+"-options-"+sec+"-"+size.Width);}
    var d=Readiness.Clone(shell.Store.Config);d.Backend="d3d12";d.Aspect="16:9";d.Scale=2;shell.Store.Config=d;shell.ShowOptions("display");var warn=Texts((DependencyObject)shell.Window.Content).ToList();seen.AddRange(warn);
    if(!warn.Any(t=>t.Contains(shell.T["d3dWarning"]))||!warn.Any(t=>t.Contains(shell.T["wideWarning"])))throw new Exception("D3D12/16:9 warnings missing");Save(shell,Path.Combine(root,"options-display-warnings-"+lang+".png"),1040,1100);rows.Add(lang+"-warnings-d3d12-16:9 shown");
    shell.Store.Config=new Settings{Language=lang,Card=d.Card,Install=d.Install,InstallName=d.InstallName,EngineDirectory=d.EngineDirectory};
   }
   var hits=Forbidden.Where(w=>seen.Any(t=>t.IndexOf(w,StringComparison.OrdinalIgnoreCase)>=0)).ToArray();if(hits.Length>0)throw new Exception("Forbidden visible text: "+String.Join(",",hits));rows.Add("visible_text_scanned:"+seen.Count+" strings, forbidden=0");
   File.WriteAllLines(Path.Combine(root,"visible-texts.txt"),seen.Distinct());
   Json.Write(Path.Combine(root,"render-results.json"),new Tests.Result{Passed=rows.ToArray(),Success=true});return 0;
  }
  static void Save(Shell shell,string path,int width,int height){
   var element=(FrameworkElement)shell.Window.Content;shell.Window.Content=null;element.Resources=shell.Window.Resources;element.Width=width;element.Height=height;element.Measure(new Size(width,height));element.Arrange(new Rect(0,0,width,height));element.UpdateLayout();shell.Window.Dispatcher.Invoke(System.Windows.Threading.DispatcherPriority.ApplicationIdle,new Action(delegate{}));var v=new DrawingVisual();using(var dc=v.RenderOpen()){dc.DrawRectangle(new SolidColorBrush(Color.FromRgb(16,16,20)),null,new Rect(0,0,width,height));dc.DrawRectangle(new VisualBrush(element),null,new Rect(0,0,width,height));}var bmp=new RenderTargetBitmap(width,height,96,96,PixelFormats.Pbgra32);bmp.Render(v);var png=new PngBitmapEncoder();png.Frames.Add(BitmapFrame.Create(bmp));using(var f=File.Create(path))png.Save(f);shell.Window.Content=element;
  }
 }
}
