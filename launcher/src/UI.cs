using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Globalization;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;

namespace TekkenTagNativeRecomp.Launcher {
 [System.Runtime.Serialization.DataContract] public class LanguageInfo { [System.Runtime.Serialization.DataMember] public string Code,Name; }
 public sealed class Localizer {
  public static LanguageInfo[] Languages=Json.Read<LanguageInfo[]>(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"locales","languages.json"));
  public static bool Available(string code){return Languages.Any(x=>String.Equals(x.Code,code,StringComparison.OrdinalIgnoreCase));}
  public string Language;public Dictionary<string,string> Words;
  public Localizer(string lang){Load(lang);}
  public void Load(string lang){Language=Available(lang)?Languages.First(x=>String.Equals(x.Code,lang,StringComparison.OrdinalIgnoreCase)).Code:"en";if(!System.Text.RegularExpressions.Regex.IsMatch(Language,@"^[a-z]{2}(?:-[A-Z]{2})?$"))throw new InvalidDataException("Invalid language code");Words=Json.Read<Dictionary<string,string>>(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"locales",Language+".json"));var fallback=Json.Read<Dictionary<string,string>>(Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"locales","en.json"));foreach(var item in fallback)if(!Words.ContainsKey(item.Key))Words[item.Key]=item.Value;}
  public string this[string key]{get{string value;if(!Words.TryGetValue(key,out value))throw new InvalidDataException("Missing translation: "+key);return value;}}
 }
 public enum GameStatus{Uncompiled,Compiling,Ready,Incomplete,Incompatible,Recoverable,Checking}
 public static class Readiness {
  public static GameStatus Inspect(Store s,string workspace){
   if(s.ConfigBlocked)return GameStatus.Recoverable;
   var marker=Path.Combine(s.Config.Install,"installation-v1.json");if(!File.Exists(marker))return Directory.Exists(s.Config.Install)&&Directory.EnumerateFileSystemEntries(s.Config.Install).Any()?GameStatus.Incomplete:GameStatus.Uncompiled;
   try{
    var raw=Json.Read<Installation>(marker);if(raw.Schema!=1||raw.ContentAbi!="ttt-slus20001-v2-1")return GameStatus.Incompatible;if(raw.State!="ResourcesReady")return GameStatus.Incomplete;
    var svc=new Service(s);var i=svc.ReadInstall();if(i.IsoHash!=Catalog.IsoHash||i.ElfHash!=Catalog.ElfHash||i.IsoLength!=Catalog.IsoBytes)return GameStatus.Incompatible;var e=Catalog.Get(s.Config.Engine);svc.CheckEngine(e,svc.FindEngine(e,workspace));
    var elf=Files.Child(s.Config.Install,"resources/game.elf");if(!File.Exists(elf)||Files.Hash(elf)!=Catalog.ElfHash)return GameStatus.Incomplete;
    if(!File.Exists(i.IsoPath))return GameStatus.Recoverable;
    var info=new FileInfo(i.IsoPath);if(info.Length!=i.IsoLength||info.LastWriteTimeUtc.Ticks!=i.IsoWriteTicks)return GameStatus.Recoverable;using(var disc=new Disc(i.IsoPath))disc.Verify(null,CancellationToken.None);
    return GameStatus.Ready;
   }catch(InvalidDataException){return GameStatus.Incompatible;}catch{return GameStatus.Recoverable;}
  }
  public static Settings Clone(Settings s){using(var stream=new MemoryStream()){var ser=new System.Runtime.Serialization.Json.DataContractJsonSerializer(typeof(Settings),new System.Runtime.Serialization.Json.DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true});ser.WriteObject(stream,s);stream.Position=0;return (Settings)ser.ReadObject(stream);}}
 }
 public class Shell {
  public const string VisibleName="Tekken Tag Native Recomp",VisibleVersion="v0.1.0";
  public readonly Window Window;public readonly Store Store;public readonly Service Service;public readonly string Workspace;
  public Localizer T;public GameStatus State=GameStatus.Checking;public List<string> MainActions=new List<string>();public Dictionary<string,Button> ActionButtons=new Dictionary<string,Button>();
  public string OptionsSection="display";
  Grid root;ContentControl content;TextBlock stateText;ProgressBar bar;bool busy;CancellationTokenSource cancel;DispatcherTimer padTimer;ushort oldButtons;Settings draft;
  static Brush B(string color){return (Brush)new BrushConverter().ConvertFromString(color);}
  public Shell(Store store,string workspace,bool tests=false){
   Store=store;Service=new Service(store);Workspace=workspace;
   var language=store.Config.Language;if(!Localizer.Available(language))language=Localizer.Available(CultureInfo.CurrentUICulture.Name)?CultureInfo.CurrentUICulture.Name:(Localizer.Available(CultureInfo.CurrentUICulture.TwoLetterISOLanguageName)?CultureInfo.CurrentUICulture.TwoLetterISOLanguageName:"en");Store.Config.Language=language;T=new Localizer(language);
   Window=new Window{Title=VisibleName+" — "+VisibleVersion,Width=1040,Height=700,MinWidth=600,MinHeight=420,WindowStartupLocation=WindowStartupLocation.CenterScreen,Background=B("#101014"),Foreground=B("#F5F5F5"),FontFamily=new FontFamily("Segoe UI"),FontSize=15,UseLayoutRounding=true};
   Window.Width=Math.Min(Window.Width,SystemParameters.WorkArea.Width-24);Window.Height=Math.Min(Window.Height,SystemParameters.WorkArea.Height-24);
   using(var icon=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("TT.ico"))Window.Icon=BitmapFrame.Create(icon,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
   var styles=new ResourceDictionary();
   var style=new Style(typeof(Button));style.Setters.Add(new Setter(Control.BackgroundProperty,B("#242428")));style.Setters.Add(new Setter(Control.ForegroundProperty,Brushes.White));style.Setters.Add(new Setter(Control.BorderBrushProperty,B("#C42535")));style.Setters.Add(new Setter(Control.BorderThicknessProperty,new Thickness(1)));style.Setters.Add(new Setter(Control.PaddingProperty,new Thickness(18,10,18,10)));style.Setters.Add(new Setter(Control.FontSizeProperty,17.0));style.Setters.Add(new Setter(FrameworkElement.MinHeightProperty,46.0));style.Setters.Add(new Setter(FrameworkElement.MarginProperty,new Thickness(0,4,8,4)));styles.Add(typeof(Button),style);Window.Resources=styles;
   Window.Closing+=(s,e)=>{if(busy){e.Cancel=true;MessageBox.Show(Window,T["busyClose"],T["errorTitle"]);}};
   Window.Closed+=(s,e)=>{if(padTimer!=null)padTimer.Stop();};
   Window.SizeChanged+=(s,e)=>{if(draft==null&&!busy&&Math.Abs(e.PreviousSize.Width-e.NewSize.Width)>40)ShowMenu();};
   padTimer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(100)};padTimer.Tick+=(s,e)=>PadTick();padTimer.Start();
   if(tests){State=GameStatus.Uncompiled;ShowMenu();}else{ShowMenu();Window.Loaded+=async(s,e)=>await Refresh();}
  }
  public static string StateKey(GameStatus s){switch(s){case GameStatus.Ready:return "ready";case GameStatus.Compiling:return "verifying";case GameStatus.Incomplete:return "incomplete";case GameStatus.Incompatible:return "incompatible";case GameStatus.Recoverable:return "recoverable";case GameStatus.Checking:return "checking";default:return "noIso";}}
  TextBlock Text(string s,int size=15,string color="#D0D0D5"){return new TextBlock{Text=s,FontSize=size,Foreground=B(color),TextWrapping=TextWrapping.Wrap,Margin=new Thickness(0,4,0,10)};}
  Button Button(string key,Action a){var b=new Button{Content=T[key]};System.Windows.Automation.AutomationProperties.SetName(b,T[key]);b.Click+=(s,e)=>{try{a();}catch(Exception ex){Error(ex,"errorGeneric");}};return b;}
  void Frame(){
   root=new Grid();root.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});root.RowDefinitions.Add(new RowDefinition());root.RowDefinitions.Add(new RowDefinition{Height=GridLength.Auto});
   var header=new DockPanel{LastChildFill=true};var lang=new ComboBox{ItemsSource=Localizer.Languages.Select(x=>x.Name).ToArray(),SelectedIndex=Array.FindIndex(Localizer.Languages,x=>x.Code==T.Language),MinWidth=116,Height=34,Foreground=Brushes.Black,VerticalAlignment=VerticalAlignment.Top};System.Windows.Automation.AutomationProperties.SetName(lang,T["language"]);DockPanel.SetDock(lang,Dock.Right);header.Children.Add(lang);lang.SelectionChanged+=(s,e)=>{if(busy)return;if(lang.SelectedIndex<0)return;var l=Localizer.Languages[lang.SelectedIndex].Code;if(draft!=null){draft.Language=l;T.Load(l);ShowOptions(OptionsSection,false);}else{Store.Config.Language=l;T.Load(l);if(!Store.ConfigBlocked)Store.Save();ShowMenu();}};
   var name=new StackPanel();name.Children.Add(Text(VisibleName.ToUpperInvariant(),23,"#FFFFFF"));name.Children.Add(Text(VisibleName+" — "+VisibleVersion,12,"#E0404F"));header.Children.Add(name);root.Children.Add(header);
   content=new ContentControl{Margin=new Thickness(0,8,0,6)};Grid.SetRow(content,1);root.Children.Add(content);
   var footer=Text(T["footer"],11,"#99999F");footer.Margin=new Thickness(0,2,0,0);Grid.SetRow(footer,2);root.Children.Add(footer);Window.Content=new Border{Padding=new Thickness(24,16,24,12),Background=B("#101014"),Child=root};
  }
  bool Compact{get{return Window.Width<820||Window.Height<560;}}
  public void ShowMenu(){draft=null;Frame();MainActions=new List<string>{"play","selectIso","settings","exit"};ActionButtons.Clear();
   var grid=new Grid();grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(Compact?1:1.25,GridUnitType.Star)});if(!Compact)grid.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(1,GridUnitType.Star)});
   var left=new StackPanel{MaxWidth=480,VerticalAlignment=VerticalAlignment.Center,HorizontalAlignment=HorizontalAlignment.Left};
   stateText=Text(T[StateKey(State)],14,State==GameStatus.Ready?"#B8D5BC":"#C8C8CF");left.Children.Add(stateText);
   var primary=State==GameStatus.Ready?"play":"selectIso";
   foreach(var key in MainActions){var k=key;var button=Button(k,()=>{if(k=="play")Play();else if(k=="selectIso")SelectIso();else if(k=="settings")ShowOptions("display");else Window.Close();});button.Content=T[k].ToUpperInvariant();button.Height=Compact?46:54;button.FontSize=Compact?17:19;button.HorizontalContentAlignment=HorizontalAlignment.Left;
    button.IsEnabled=!busy&&State!=GameStatus.Checking&&(k!="play"||State==GameStatus.Ready);if(k=="exit")button.IsEnabled=!busy;if(k==primary&&button.IsEnabled){button.Background=B("#BF2033");button.FontWeight=FontWeights.SemiBold;}
    ActionButtons[k]=button;left.Children.Add(button);
    if(k=="selectIso"){
     bar=new ProgressBar{Height=5,Margin=new Thickness(0,6,8,4),Minimum=0,Maximum=100,IsIndeterminate=busy,Visibility=busy?Visibility.Visible:Visibility.Collapsed,Foreground=B("#D52B3D")};left.Children.Add(bar);
     if(busy){var c=Button("cancel",()=>{if(cancel!=null)cancel.Cancel();});left.Children.Add(c);}
     if(State==GameStatus.Incompatible||State==GameStatus.Incomplete||State==GameStatus.Recoverable)left.Children.Add(Text(T["installationHelp"],12,"#F3B0B5"));
     var info=new StackPanel();info.Children.Add(Text(T["legalTitle"],14,"#FFFFFF"));info.Children.Add(Text(T["legalText"],12));var ed=Text(T["edition"],12,"#B9B9C0");ed.Margin=new Thickness(0,0,0,4);info.Children.Add(ed);
     left.Children.Add(new Border{BorderBrush=B("#3A3A42"),BorderThickness=new Thickness(1),Background=B("#16161B"),Padding=new Thickness(12,6,12,4),Margin=new Thickness(0,4,8,8),Child=info});
    }
   }
   grid.Children.Add(left);
   if(!Compact){var mark=new StackPanel{MaxWidth=300,VerticalAlignment=VerticalAlignment.Center,HorizontalAlignment=HorizontalAlignment.Center};mark.Children.Add(Text("TT",120,"#D22639"));mark.Children.Add(Text(T["playHelp"],13));Grid.SetColumn(mark,1);grid.Children.Add(mark);}
   content.Content=new ScrollViewer{Content=grid,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};
  }
  public async Task Refresh(){State=GameStatus.Checking;ShowMenu();State=await Task.Run(()=>Readiness.Inspect(Store,Workspace));Store.Event("session",State.ToString());ShowMenu();}
  void Error(Exception ex,string key){bool logged=true;try{Store.Event("errors",ex.GetType().Name);File.AppendAllText(Path.Combine(Store.Root,"Logs","details.log"),DateTime.UtcNow.ToString("o")+" "+ex+Environment.NewLine);}catch{logged=false;}MessageBox.Show(Window,T[key]+(logged?"":Environment.NewLine+T["logUnavailable"]),T["errorTitle"],MessageBoxButton.OK,MessageBoxImage.Warning);}
  bool Running(){try{var exe=Path.Combine(Workspace,"bin",Catalog.EngineExe);return Process.GetProcessesByName(Path.GetFileNameWithoutExtension(Catalog.EngineExe)).Any(p=>{try{return String.Equals(p.MainModule.FileName,exe,StringComparison.OrdinalIgnoreCase);}catch{return true;}});}catch{return true;}}
  async void SelectIso(){
   if(busy)return;if(Running()){MessageBox.Show(Window,T["gameRunning"]);return;}
   var dlg=new OpenFileDialog{Title=T["selectIsoTitle"],Filter=T["isoFilter"]};if(dlg.ShowDialog(Window)!=true)return;
   busy=true;cancel=new CancellationTokenSource();State=GameStatus.Compiling;ShowMenu();
   try{
    var name=Store.Config.InstallName;var target=Files.Child(Store.Root,name);
    // A damaged previous preparation is kept in place; a new managed folder is written instead.
    if(Directory.Exists(target)&&Directory.EnumerateFileSystemEntries(target).Any()){
     bool reusable=false;try{reusable=Files.Hash(Path.Combine(target,"resources","game.elf"))==Catalog.ElfHash;}catch{}if(!reusable){name="Installation-"+Guid.NewGuid().ToString("N").Substring(0,8);target=Files.Child(Store.Root,name);}
    }
    var ct=cancel.Token;await Task.Run(()=>Service.Prepare(dlg.FileName,target,value=>Window.Dispatcher.BeginInvoke(new Action(()=>{bar.IsIndeterminate=false;bar.Value=value;stateText.Text=T["verifying"]+" · "+value+" %";})),ct));Store.Config.InstallName=name;Store.Save();State=await Task.Run(()=>Readiness.Inspect(Store,Workspace));
   }catch(OperationCanceledException){MessageBox.Show(Window,T["canceled"]);State=GameStatus.Incomplete;}catch(InvalidDataException ex){Error(ex,"errorIso");State=GameStatus.Incompatible;}catch(Exception ex){Error(ex,"errorPrepare");State=GameStatus.Recoverable;}finally{busy=false;cancel.Dispose();cancel=null;ShowMenu();}
  }
  async void Play(){if(busy||State!=GameStatus.Ready)return;if(Running()){MessageBox.Show(Window,T["gameRunning"]);return;}busy=true;ShowMenu();try{
   var child=await Service.Launch(Workspace);Store.Event("session","started");busy=false;if(Store.Config.CloseOnPlay)Window.Close();else{Window.WindowState=WindowState.Minimized;padTimer.Stop();await Task.Run(()=>child.WaitForExit());Window.WindowState=WindowState.Normal;padTimer.Start();await Refresh();}
   }catch(Exception ex){busy=false;State=GameStatus.Recoverable;Error(ex,"errorLaunch");ShowMenu();}}
  void Combo(StackPanel p,string key,string[] labels,int index,Action<int> changed){p.Children.Add(Text(T[key],13));var b=new ComboBox{ItemsSource=labels,SelectedIndex=index,Foreground=Brushes.Black,Height=38,MinWidth=260,MaxWidth=560,HorizontalAlignment=HorizontalAlignment.Left,Margin=new Thickness(0,0,0,8)};System.Windows.Automation.AutomationProperties.SetName(b,T[key]);b.SelectionChanged+=(s,e)=>{if(b.SelectedIndex>=0)changed(b.SelectedIndex);};p.Children.Add(b);}
  void Check(StackPanel p,string key,bool value,Action<bool> changed){var cb=new CheckBox{Content=T[key],IsChecked=value,Foreground=Brushes.White,MinHeight=36,Margin=new Thickness(0,5,0,5)};cb.Click+=(s,e)=>changed(cb.IsChecked==true);p.Children.Add(cb);}
  void Row(StackPanel p,params Button[] b){var row=new WrapPanel{Margin=new Thickness(0,10,0,6)};foreach(var x in b)row.Children.Add(x);p.Children.Add(row);}
  TextBlock Warning(string key){return Text("⚠ "+T[key],12,"#F3B0B5");}
  public void ShowOptions(string section,bool clone=true){if(clone)draft=Readiness.Clone(Store.Config);OptionsSection=section;Frame();
   var p=new StackPanel{Margin=new Thickness(4),MaxWidth=760,HorizontalAlignment=HorizontalAlignment.Left};p.Children.Add(Text(T["settings"].ToUpperInvariant(),24,"#FFFFFF"));
   var tabs=new WrapPanel{Margin=new Thickness(0,0,0,8)};foreach(var s in new[]{"display","controls"}){var sec=s;var t=Button(sec,()=>ShowOptions(sec,false));t.Content=T[sec].ToUpperInvariant();if(sec==section){t.Background=B("#BF2033");t.FontWeight=FontWeights.SemiBold;}tabs.Children.Add(t);}p.Children.Add(tabs);
   if(section=="display"){
    Combo(p,"backend",new[]{T["vulkan"],T["d3d"]},draft.Backend=="d3d12"?1:0,i=>{draft.Backend=i==1?"d3d12":"vulkan";ShowOptions("display",false);});if(draft.Backend=="d3d12")p.Children.Add(Warning("d3dWarning"));
    var outputs=new[]{"auto","960x720","1280x720","1920x1080","2560x1440"};Combo(p,"output",new[]{T["automatic"],"960×720","1280×720","1920×1080","2560×1440"},Math.Max(0,Array.IndexOf(outputs,draft.Output)),i=>draft.Output=outputs[i]);
    Combo(p,"internal",new[]{"x1 · 640×448","x2 · 1280×896","x3 · 1920×1344"},draft.Scale-1,i=>{draft.Scale=i+1;ShowOptions("display",false);});if(draft.Scale>1)p.Children.Add(Warning("scaleWarning"));
    Combo(p,"aspect",new[]{"4:3",T["wide"]},draft.Aspect=="16:9"?1:0,i=>{draft.Aspect=i==0?"4:3":"16:9";ShowOptions("display",false);});if(draft.Aspect=="16:9")p.Children.Add(Warning("wideWarning"));
    Combo(p,"mode",new[]{T["window"],T["fullscreen"]},draft.Mode=="borderless"?1:0,i=>draft.Mode=i==1?"borderless":"window");p.Children.Add(Text(T["displayHelp"],12));
   }else{
    p.Children.Add(Text(T["player1"],18,"#EF5363"));p.Children.Add(Text(T["player1Text"],13));
    p.Children.Add(Text(T["player2"],18,"#EF5363"));p.Children.Add(Text(T["player2Text"],13));
    p.Children.Add(Text(T["detected"],18,"#EF5363"));p.Children.Add(Text(DetectedControllers(),13,"#FFFFFF"));p.Children.Add(Text(T["detectedHelp"],12));
    p.Children.Add(Text(T["layout"],18,"#EF5363"));p.Children.Add(Text(T["layoutText"],13));
    p.Children.Add(Text(T["inGame"],18,"#EF5363"));p.Children.Add(Text(T["inGameText"],13));
    Check(p,"padNav",draft.PadNavigation,x=>draft.PadNavigation=x);
    Row(p,Button("refresh",()=>ShowOptions("controls",false)));
   }
   Row(p,Button("save",()=>{if(Running()){MessageBox.Show(Window,T["gameRunning"]);return;}if(Store.ConfigBlocked&&MessageBox.Show(Window,T["defaultsConfirm"],T["settings"],MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;Store.Config=draft;Store.ConfigBlocked=false;Store.Save();T.Load(Store.Config.Language);draft=null;ShowMenu();}),
    Button("cancel",()=>{draft=null;T.Load(Store.Config.Language);ShowMenu();}),
    Button("defaults",()=>{if(MessageBox.Show(Window,T["defaultsConfirm"],T["settings"],MessageBoxButton.YesNo)!=MessageBoxResult.Yes)return;draft=new Settings{Card=Store.Config.Card,Install=Store.Config.Install,InstallName=Store.Config.InstallName,EngineDirectory=Store.Config.EngineDirectory,Language=T.Language};ShowOptions(OptionsSection,false);}));
   content.Content=new ScrollViewer{Content=p,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled};
  }
  [StructLayout(LayoutKind.Sequential)]struct PadState{public uint packet;public ushort buttons;public byte lt,rt;public short lx,ly,rx,ry;}
  [DllImport("xinput1_4.dll")]static extern uint XInputGetState(uint n,out PadState s);
  public string DetectedControllers(){var rows=new List<string>();for(uint i=0;i<4;i++){PadState s;bool on=false;try{on=XInputGetState(i,out s)==0;}catch{}rows.Add(String.Format(T["xinputSlot"],i+1)+": "+(on?T["connected"]:T["notConnected"]));}return String.Join(Environment.NewLine,rows);}
  void PadTick(){if(!Window.IsActive||busy||!Store.Config.PadNavigation)return;PadState pad;try{if(XInputGetState(0,out pad)!=0)return;}catch{return;}ushort edge=(ushort)(pad.buttons&~oldButtons);oldButtons=pad.buttons;var focus=Keyboard.FocusedElement as UIElement;if(focus==null)return;var combo=focus as ComboBox;if(combo!=null&&combo.IsDropDownOpen){if((edge&1)!=0)combo.SelectedIndex=Math.Max(0,combo.SelectedIndex-1);if((edge&2)!=0)combo.SelectedIndex=Math.Min(combo.Items.Count-1,combo.SelectedIndex+1);if((edge&0x1000)!=0)combo.IsDropDownOpen=false;return;}if((edge&5)!=0)focus.MoveFocus(new TraversalRequest(FocusNavigationDirection.Previous));if((edge&10)!=0)focus.MoveFocus(new TraversalRequest(FocusNavigationDirection.Next));if((edge&0x1000)!=0){var b=focus as Button;if(b!=null)b.RaiseEvent(new RoutedEventArgs(System.Windows.Controls.Button.ClickEvent));if(combo!=null)combo.IsDropDownOpen=true;var cb=focus as CheckBox;if(cb!=null){cb.IsChecked=cb.IsChecked!=true;cb.RaiseEvent(new RoutedEventArgs(CheckBox.ClickEvent));}}}
 }
 public static class Program {
  public static string FindWorkspace(){return AppDomain.CurrentDomain.BaseDirectory;}
  [STAThread]public static int Main(string[] args){var workspace=FindWorkspace();var root=Path.Combine(workspace,"datos");for(int i=0;i+1<args.Length;i++){if(args[i]=="--data-root")root=Path.GetFullPath(args[i+1]);if(args[i]=="--workspace")workspace=Path.GetFullPath(args[i+1]);}
   try{
    if(args.Contains("--ui-play-smoke"))return LauncherTests.PlayAndClose(root,workspace);if(args.Contains("--self-test"))return Tests.Run(root,workspace);if(args.Contains("--engine-tests"))return Tests.EngineRuns(root,workspace);if(args.Contains("--launcher-tests"))return LauncherTests.Run(root,workspace);
    var store=new Store(root);store.Config.EngineDirectory=Path.Combine(workspace,"bin");store.Config.Install=Files.Child(root,store.Config.InstallName);
    if(String.IsNullOrEmpty(store.Config.Card)||!File.Exists(store.Config.Card))store.Config.Card=Service.EnsureCard(Path.Combine(root,"Saves","Card1.ps2"));
    var app=new Application();var shell=new Shell(store,workspace,args.Contains("--render-tests"));if(args.Contains("--render-tests"))return LauncherTests.Render(shell,root);return app.Run(shell.Window);
   }catch(Exception ex){try{Directory.CreateDirectory(root);File.AppendAllText(Path.Combine(root,"startup-error.log"),ex+Environment.NewLine);}catch{}if(args.Any(x=>x.Contains("tests")||x=="--self-test"))return 1;MessageBox.Show(CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="es"?"No se puede abrir Tekken Tag Native Recomp. Comprueba los archivos del paquete y el registro local.":"Cannot open Tekken Tag Native Recomp. Check the package files and the local log.",Shell.VisibleName);return 1;}
  }
 }
}
