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
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using Microsoft.Win32;

namespace PunoLauncher {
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
    return Builder.Ready(e,svc.FindEngine(e,workspace),s.Config.EngineExe)?GameStatus.Ready:GameStatus.Incomplete;
   }catch(InvalidDataException){return GameStatus.Incompatible;}catch{return GameStatus.Recoverable;}
  }
  public static Settings Clone(Settings s){using(var stream=new MemoryStream()){var ser=new System.Runtime.Serialization.Json.DataContractJsonSerializer(typeof(Settings),new System.Runtime.Serialization.Json.DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true});ser.WriteObject(stream,s);stream.Position=0;return (Settings)ser.ReadObject(stream);}}
 }
 public enum Nav{Up,Down,Left,Right,Accept,Back,PrevPage,NextPage}

 // Fila de ajuste: toda la fila recibe el foco. Izquierda y derecha cambian el valor; aceptar pasa al siguiente o ejecuta.
 public sealed class Row : Button {
  public string Id;public Func<string> Value,Help;public Func<bool> On,Active;public Func<int> Level;public Action<int> Adjust;public Action Run;
  public TextBlock Title,HelpText,ValueText;public Border Pill,Bar;public FrameworkElement Knob;public TextBlock[] Arrows;
 }

 public class Shell {
  public readonly Window Window;public readonly Store Store;public readonly Service Service;public readonly string Workspace;
  public Localizer T;public GameStatus State=GameStatus.Checking;public string PageId="play";public readonly List<Row> Rows=new List<Row>();
  public Pads Pads;public bool AutoPlay,Updated;public IronUpdater.Release Newer;ScrollViewer dialogText;public bool DialogOpen{get{return dialog!=null;}}
  Grid layers;Grid root;StackPanel side;ContentControl body;ScaleTransform zoom=new ScaleTransform(1,1);TextBlock hints,stateText;ProgressBar bar;
  Border dialog;UIElement before;bool busy,testMode;CancellationTokenSource cancel;DispatcherTimer padTimer;
  readonly bool[] held=new bool[8];readonly int[] repeat=new int[8];Func<int,bool> capturePad;Func<Key,bool> captureKey;int player;
  static readonly BrushConverter brushes=new BrushConverter();static Brush B(string color){return (Brush)brushes.ConvertFromString(color);}
  const string Red="#D42A40",Text1="#F4F4F6",Text2="#A6A7B0",Panel="#17181E",Line="#26272F";

  public Shell(Store store,string workspace,bool tests=false){
   Store=store;Service=new Service(store);Workspace=workspace;testMode=tests;
   var language=store.Config.Language;if(!Localizer.Available(language))language=Localizer.Available(CultureInfo.CurrentUICulture.Name)?CultureInfo.CurrentUICulture.Name:(Localizer.Available(CultureInfo.CurrentUICulture.TwoLetterISOLanguageName)?CultureInfo.CurrentUICulture.TwoLetterISOLanguageName:"en");Store.Config.Language=language;T=new Localizer(language);
   var work=SystemParameters.WorkArea;
   Window=new Window{Title="Tekken Tag Tournament — Native Recomp",Width=Math.Min(1120,work.Width-24),Height=Math.Min(700,work.Height-24),MinWidth=640,MinHeight=400,WindowStartupLocation=WindowStartupLocation.CenterScreen,Background=B("#0E0F13"),Foreground=B(Text1),FontFamily=new FontFamily("Segoe UI"),FontSize=15,UseLayoutRounding=true};
   if(!tests&&work.Height<780)Window.WindowState=WindowState.Maximized;   // consola portatil o pantalla pequena
   TextOptions.SetTextFormattingMode(Window,TextFormattingMode.Ideal);
   using(var icon=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("TT.ico"))Window.Icon=BitmapFrame.Create(icon,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
   Window.Resources=(ResourceDictionary)XamlReader.Parse(Styles);
   Window.Closing+=(s,e)=>{if(busy){e.Cancel=true;Message(T["errorTitle"],T["busyClose"]);}};
   Window.Closed+=(s,e)=>{if(padTimer!=null)padTimer.Stop();if(Pads!=null)Pads.Dispose();};
   Window.PreviewKeyDown+=(s,e)=>e.Handled=KeyPressed(e.Key==Key.System?e.SystemKey:e.Key,e.IsRepeat);
   if(!tests)Window.Activated+=(s,e)=>{if(!busy&&dialog==null&&IronMenu.Import(Store))Open(PageId);};   // el juego pudo cambiar ajustes con el launcher abierto
   Window.SizeChanged+=(s,e)=>Fit(e.NewSize.Width,e.NewSize.Height);
   if(tests)State=GameStatus.Uncompiled;
   Build();if(!tests){Window.Loaded+=async(s,e)=>{StartPads();FocusSide();await Refresh();if(AutoPlay&&State==GameStatus.Ready){Play();return;}if(Updated&&dialog==null)Message(T["updated"],T["updatedHelp"].Replace("{v}",Product.Version));else if(Store.Config.AutoUpdate&&!RecompLauncherIntegration.Managed)await AutoCheck();};}
  }
  // El tamano de letra acompana a la ventana: se lee igual en 7 pulgadas que en un monitor grande.
  public void Fit(double w,double h){if(w<=0||h<=0||Double.IsNaN(w)||Double.IsNaN(h))return;var z=Math.Max(0.8,Math.Min(2.6,Math.Min(w/1060,h/640)));zoom.ScaleX=zoom.ScaleY=z;}
  const string Styles=@"<ResourceDictionary xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>
 <Style TargetType='Button'>
  <Setter Property='Foreground' Value='#F4F4F6'/><Setter Property='Background' Value='#22232B'/><Setter Property='BorderBrush' Value='Transparent'/><Setter Property='BorderThickness' Value='2'/>
  <Setter Property='Padding' Value='16,8'/><Setter Property='FontSize' Value='15'/><Setter Property='FocusVisualStyle' Value='{x:Null}'/><Setter Property='Cursor' Value='Hand'/>
  <Setter Property='Template'><Setter.Value><ControlTemplate TargetType='Button'>
   <Border x:Name='b' Background='{TemplateBinding Background}' BorderBrush='{TemplateBinding BorderBrush}' BorderThickness='{TemplateBinding BorderThickness}' CornerRadius='7' Padding='{TemplateBinding Padding}'>
    <ContentPresenter HorizontalAlignment='{TemplateBinding HorizontalContentAlignment}' VerticalAlignment='{TemplateBinding VerticalContentAlignment}'/></Border>
   <ControlTemplate.Triggers>
    <Trigger Property='IsMouseOver' Value='True'><Setter TargetName='b' Property='Opacity' Value='0.88'/></Trigger>
    <Trigger Property='IsKeyboardFocused' Value='True'><Setter TargetName='b' Property='BorderBrush' Value='#FF5A6E'/></Trigger>
    <Trigger Property='IsEnabled' Value='False'><Setter TargetName='b' Property='Opacity' Value='0.4'/></Trigger>
   </ControlTemplate.Triggers></ControlTemplate></Setter.Value></Setter>
 </Style>
 <Style TargetType='ScrollBar'><Setter Property='Width' Value='8'/><Setter Property='MinWidth' Value='8'/><Setter Property='Template'><Setter.Value><ControlTemplate TargetType='ScrollBar'>
  <Track x:Name='PART_Track' IsDirectionReversed='True'><Track.Thumb><Thumb><Thumb.Template><ControlTemplate TargetType='Thumb'><Border Background='#4A4B57' CornerRadius='4' Margin='1,0,1,0'/></ControlTemplate></Thumb.Template></Thumb></Track.Thumb></Track>
 </ControlTemplate></Setter.Value></Setter></Style>
</ResourceDictionary>";

  // ---- Piezas ----------------------------------------------------------------------------------------------------------
  static TextBlock Text(string s,double size=15,string color=Text2){return new TextBlock{Text=s,FontSize=size,Foreground=B(color),TextWrapping=TextWrapping.Wrap};}
  void Guard(Action a,string key="errorGeneric"){try{a();}catch(Exception ex){Error(ex,key);}}
  Button Btn(string text,Action a,bool strong=false){var b=new Button{Content=text,Margin=new Thickness(0,0,10,0),MinHeight=40};if(strong){b.Background=B("#BF2033");b.FontWeight=FontWeights.SemiBold;}System.Windows.Automation.AutomationProperties.SetName(b,text);b.Click+=(s,e)=>Guard(a);return b;}
  void SaveNow(){if(!Store.ConfigBlocked)Store.Save();}
  public Row Make(Row r,string title){
   r.Tag="row";r.Style=(Style)Window.Resources[typeof(Button)];r.Background=B(Panel);r.HorizontalContentAlignment=HorizontalAlignment.Stretch;r.Padding=new Thickness(14,7,10,7);r.Margin=new Thickness(0,0,0,5);r.MinHeight=50;
   var g=new DockPanel{LastChildFill=true};var right=new StackPanel{Orientation=Orientation.Horizontal,VerticalAlignment=VerticalAlignment.Center};DockPanel.SetDock(right,Dock.Right);g.Children.Add(right);
   if(r.On!=null){r.Knob=new Border{Width=18,Height=18,CornerRadius=new CornerRadius(9),Background=Brushes.White,Margin=new Thickness(3)};r.Pill=new Border{Width=46,Height=24,CornerRadius=new CornerRadius(12),Child=r.Knob,Margin=new Thickness(0,0,6,0)};right.Children.Add(r.Pill);}
   else if(r.Adjust!=null){r.Arrows=new[]{Arrow(r,"◀",-1),Arrow(r,"▶",1)};right.Children.Add(r.Arrows[0]);
    r.ValueText=Text("",15,Text1);r.ValueText.TextAlignment=TextAlignment.Center;r.ValueText.VerticalAlignment=VerticalAlignment.Center;r.ValueText.TextWrapping=TextWrapping.NoWrap;r.ValueText.FontWeight=FontWeights.SemiBold;
    if(r.Level!=null){var c=new StackPanel{Width=190};c.Children.Add(r.ValueText);r.Bar=new Border{Height=5,CornerRadius=new CornerRadius(2.5),Background=B(Red),HorizontalAlignment=HorizontalAlignment.Left};var track=new Border{Height=5,CornerRadius=new CornerRadius(2.5),Background=B("#34353F"),Child=r.Bar,Margin=new Thickness(4,3,4,0)};c.Children.Add(track);right.Children.Add(c);}
    else{r.ValueText.Width=190;right.Children.Add(r.ValueText);}right.Children.Add(r.Arrows[1]);}
   else if(r.Value!=null){r.ValueText=Text("",15,Text1);r.ValueText.Margin=new Thickness(0,0,8,0);r.ValueText.FontWeight=FontWeights.SemiBold;right.Children.Add(r.ValueText);}
   var left=new StackPanel{VerticalAlignment=VerticalAlignment.Center,Margin=new Thickness(0,0,12,0)};r.Title=Text(title,16,Text1);left.Children.Add(r.Title);if(r.Help!=null){r.HelpText=Text("",12.5);left.Children.Add(r.HelpText);}g.Children.Add(left);r.Content=g;
   System.Windows.Automation.AutomationProperties.SetName(r,title);
   r.Click+=(s,e)=>Guard(()=>{if(r.Active!=null&&!r.Active())return;if(r.Run!=null)r.Run();else Change(r,1);});
   Rows.Add(r);return r;}
  TextBlock Arrow(Row r,string glyph,int step){var a=new TextBlock{Text=glyph,FontSize=15,Width=30,TextAlignment=TextAlignment.Center,VerticalAlignment=VerticalAlignment.Center,Foreground=B("#8A8B95"),Background=Brushes.Transparent,Padding=new Thickness(0,8,0,8)};a.PreviewMouseLeftButtonDown+=(s,e)=>{e.Handled=true;r.Focus();Guard(()=>Change(r,step));};return a;}
  public void Change(Row r,int step){if(r.Adjust==null||r.Active!=null&&!r.Active())return;r.Adjust(step);SaveNow();Update();}
  // Relee todos los valores de la pagina: un cambio puede afectar a otra fila (nitidez, resolucion).
  public void Update(){foreach(var r in Rows){bool on=r.Active==null||r.Active();r.Opacity=on?1:0.42;if(r.Help!=null){r.HelpText.Text=r.Help();r.HelpText.Visibility=r.HelpText.Text==""?Visibility.Collapsed:Visibility.Visible;}if(r.ValueText!=null&&r.Value!=null)r.ValueText.Text=r.Value();if(r.On!=null){bool v=r.On();r.Pill.Background=B(v?Red:"#3A3B45");r.Knob.HorizontalAlignment=v?HorizontalAlignment.Right:HorizontalAlignment.Left;}if(r.Bar!=null)r.Bar.Width=182.0*r.Level()/100;System.Windows.Automation.AutomationProperties.SetHelpText(r,r.On!=null?T[r.On()?"yes":"no"]:r.Value==null?"":r.Value());}}
  Row Choice(Panel p,string id,string[] values,Func<string> get,Action<string> set,Func<string,string> label,Func<string> help=null,Func<bool> active=null){
   var r=new Row{Id=id,Value=()=>label(get()),Help=help,Active=active,Adjust=d=>{int i=Array.IndexOf(values,get());set(values[((i<0?0:i)+d+values.Length)%values.Length]);}};p.Children.Add(Make(r,T[id]));return r;}
  Row Toggle(Panel p,string id,Func<bool> get,Action<bool> set,Func<string> help=null,Func<bool> active=null){var r=new Row{Id=id,On=get,Help=help,Active=active,Adjust=d=>set(!get())};p.Children.Add(Make(r,T[id]));return r;}
  Row Slider(Panel p,string id,int step,Func<int> get,Action<int> set,Func<string> value,Func<string> help=null,Func<bool> active=null){var r=new Row{Id=id,Level=get,Value=value,Help=help,Active=active,Adjust=d=>set(Math.Max(0,Math.Min(100,get()+d*step)))};p.Children.Add(Make(r,T[id]));return r;}
  Row Command(Panel p,string id,Action run,Func<string> value=null,Func<string> help=null,string title=null){var r=new Row{Id=id,Run=run,Value=value,Help=help};p.Children.Add(Make(r,title??T[id]));return r;}
  void Heading(Panel p,string text){p.Children.Add(new TextBlock{Text=text.ToUpperInvariant(),FontSize=12.5,FontWeight=FontWeights.SemiBold,Foreground=B("#FF7486"),Margin=new Thickness(4,p.Children.Count==0?0:12,0,6)});}

  // ---- Armazon ---------------------------------------------------------------------------------------------------------
  public static readonly string[] Pages={"play","video","controls","system","saves","ironcheats","about"};
  void Build(){
   layers=new Grid{Background=B("#0E0F13")};root=new Grid{LayoutTransform=zoom};root.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(212)});root.ColumnDefinitions.Add(new ColumnDefinition());
   var left=new DockPanel{Background=B("#121319"),LastChildFill=true};
   var brand=new StackPanel{Margin=new Thickness(20,18,12,14)};var a=Text("TEKKEN TAG",21,Text1);a.FontWeight=FontWeights.Bold;brand.Children.Add(a);var b=Text("NATIVE RECOMP",12,"#FF5A6E");b.FontWeight=FontWeights.SemiBold;brand.Children.Add(b);DockPanel.SetDock(brand,Dock.Top);left.Children.Add(brand);
   var foot=Text("v"+Product.Version+(Product.Channel==""?"":" · "+(T.Language=="es"?Product.Channel:"PRIVATE"))+"\n"+T["private"],10.5,"#85868F");foot.Margin=new Thickness(20,6,10,14);DockPanel.SetDock(foot,Dock.Bottom);left.Children.Add(foot);
   side=new StackPanel{Margin=new Thickness(10,0,10,0)};KeyboardNavigation.SetDirectionalNavigation(side,KeyboardNavigationMode.Contained);
   foreach(var id in Pages.Where(x=>!x.StartsWith("iron")||Modules.Ready(x))){var page=id;var item=new Button{Content=T["page_"+id],Tag=id,HorizontalContentAlignment=HorizontalAlignment.Left,Margin=new Thickness(0,0,0,3),Padding=new Thickness(12,7,8,7),MinHeight=40,FontSize=15.5};System.Windows.Automation.AutomationProperties.SetName(item,T["page_"+id]);item.Click+=(s,e)=>{Open(page);FocusFirst();};side.Children.Add(item);}
   left.Children.Add(new ScrollViewer{Content=side,VerticalScrollBarVisibility=ScrollBarVisibility.Hidden,Focusable=false});root.Children.Add(left);
   var main=new DockPanel{Margin=new Thickness(24,18,18,8)};Grid.SetColumn(main,1);root.Children.Add(main);hints=Text("",12,"#85868F");hints.TextWrapping=TextWrapping.NoWrap;hints.Margin=new Thickness(4,6,0,0);DockPanel.SetDock(hints,Dock.Bottom);main.Children.Add(hints);
   body=new ContentControl{Focusable=false};KeyboardNavigation.SetDirectionalNavigation(body,KeyboardNavigationMode.Contained);main.Children.Add(body);
   layers.Children.Add(root);dialog=null;Window.Content=layers;Open(PageId);}
  void Hints(){bool pad=Pads!=null&&Pads.Count>0;hints.Text=T[pad?"hintsPad":"hintsKeys"];}
  public void Open(string id){PageId=id;Rows.Clear();foreach(Button x in side.Children){bool on=(string)x.Tag==id;x.Background=B(on?"#2A1A20":"#121319");x.Foreground=B(on?"#FFFFFF":"#B9BAC3");x.FontWeight=on?FontWeights.SemiBold:FontWeights.Normal;}
   var p=new StackPanel{MaxWidth=860,HorizontalAlignment=HorizontalAlignment.Stretch,Margin=new Thickness(0,0,8,0)};
   if(id=="play")PagePlay(p);else if(id=="video")PageVideo(p);else if(id=="controls")PageControls(p);else if(id=="system")PageSystem(p);else if(id=="saves")PageSaves(p);else if(id=="ironcheats")PageCheats(p);else PageAbout(p);
   body.Content=new ScrollViewer{Content=p,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,HorizontalScrollBarVisibility=ScrollBarVisibility.Disabled,Focusable=false};Update();Hints();}
  void Reopen(){var f=Keyboard.FocusedElement as Row;var id=f==null?null:f.Id;Open(PageId);if(id!=null){Window.UpdateLayout();var r=Rows.FirstOrDefault(x=>x.Id==id);if(r!=null)r.Focus();else FocusFirst();}}

  // ---- Paginas ---------------------------------------------------------------------------------------------------------
  string IsoPath(){try{return Json.Read<Installation>(Path.Combine(Store.Config.Install,"installation-v1.json")).IsoPath??"";}catch{return "";}}
  public static string StateKey(GameStatus s){switch(s){case GameStatus.Ready:return "ready";case GameStatus.Compiling:return "compiling";case GameStatus.Incomplete:return "incomplete";case GameStatus.Incompatible:return "incompatible";case GameStatus.Recoverable:return "recoverable";case GameStatus.Checking:return "checking";default:return "uncompiled";}}
  void PagePlay(StackPanel p){var c=Store.Config;bool ready=State==GameStatus.Ready,can=!busy&&State!=GameStatus.Checking;
   var card=new StackPanel();stateText=Text(T[StateKey(State)],22,ready?"#FFFFFF":"#E6E6EA");stateText.FontWeight=FontWeights.SemiBold;card.Children.Add(stateText);
   var about=Text(ready?Summary():T[State==GameStatus.Checking?"checkingHelp":busy?"preparingHelp":"needIso"],13.5);about.Margin=new Thickness(0,3,0,12);card.Children.Add(about);
   bar=new ProgressBar{Height=6,Margin=new Thickness(0,0,0,12),Maximum=100,IsIndeterminate=State==GameStatus.Checking||busy&&!testMode,Visibility=busy||State==GameStatus.Checking?Visibility.Visible:Visibility.Collapsed,Foreground=B(Red),Background=B("#34353F"),BorderThickness=new Thickness(0)};card.Children.Add(bar);
   var line=new WrapPanel();if(busy){line.Children.Add(Btn(T["cancel"],()=>{if(cancel!=null)cancel.Cancel();}));}
   else if(ready){var play=Btn(T["play"].ToUpperInvariant(),Play,true);play.FontSize=21;play.MinWidth=240;play.MinHeight=58;play.Tag="play";line.Children.Add(play);}
   else{var known=State==GameStatus.Incomplete?IsoPath():"";if(known!=""&&File.Exists(known)){var go=Btn(T["prepare"],()=>PrepareIso(known),true);go.Tag="prepare";go.IsEnabled=can;line.Children.Add(go);}var find=Btn(T["findIso"],FindIso,known=="");find.Tag="find";find.IsEnabled=can;line.Children.Add(find);var pick=Btn(T["pickIso"],PickIso);pick.Tag="pick";pick.IsEnabled=can;line.Children.Add(pick);}
   card.Children.Add(line);p.Children.Add(new Border{Child=card,Background=B(Panel),CornerRadius=new CornerRadius(9),Padding=new Thickness(22,18,22,18),Margin=new Thickness(0,0,0,12),BorderBrush=B(ready?"#5A1E2A":Line),BorderThickness=new Thickness(1)});
   if(Newer!=null&&!busy)Command(p,"newVersion",()=>OfferUpdate(Newer),()=>T["see"],()=>"v"+Product.Version+"  →  v"+Newer.Version.Text);
   if(c.CheatsActive){var w=Text(T["cheatsOn"],13.5,"#F6B9C0");w.Margin=new Thickness(4,0,0,10);p.Children.Add(w);}
   Heading(p,T["quick"]);
   Choice(p,"format",new[]{"4:3","16:9"},()=>c.Aspect,v=>{c.Aspect=v;about.Text=ready?Summary():about.Text;},v=>T[v=="4:3"?"original43":"wide169"],()=>T[c.Aspect=="4:3"?"format43":"format169"]);
   Choice(p,"quality",Settings.Qualities,()=>c.Quality,v=>{c.Quality=v;about.Text=ready?Summary():about.Text;},v=>T["q_"+v]+" "+ScaleName(v),()=>T["q_"+c.Quality+"_help"]);
   if(ready){Heading(p,T["disc"]);Command(p,"changeIso",()=>Choose(T["changeIso"],T["changeIsoHelp"],new Pick(T["findIso"],FindIso),new Pick(T["pickIso"],PickIso),new Pick(T["cancel"],null)),()=>T["change"],()=>Path.GetFileName(IsoPath()));}
  }
  string Summary(){var c=Store.Config;return String.Join("  ·  ",new[]{ApiName(c.Backend),c.OutputRes=="auto"||!c.OutputResApplies?T["automatic"]:ResName(c.OutputRes),T["q_"+c.Quality]+" "+ScaleName(c.Quality),c.Aspect});}
  static string ApiName(string v){return v=="d3d11"?"DirectX 11":v=="d3d12"?"DirectX 12":"Vulkan";}
  string ResName(string v){return v=="auto"?T["automatic"]:v+"p";}
  string ScaleName(string q){var s=Settings.Scales[Math.Max(0,Array.IndexOf(Settings.Qualities,q))];return "x"+(T.Language=="es"?s.Replace('.',','):s);}
  void PageVideo(StackPanel p){var c=Store.Config;var screens=Screens.All();var names=new[]{""}.Concat(screens.Select(s=>s.Name)).ToArray();
   Heading(p,T["image"]);
   Choice(p,"quality",Settings.Qualities,()=>c.Quality,v=>c.Quality=v,v=>T["q_"+v]+" "+ScaleName(v),()=>T["q_"+c.Quality+"_help"]);
   Choice(p,"outputRes",Settings.OutputResolutions,()=>c.OutputResApplies?c.OutputRes:"auto",v=>c.OutputRes=v,ResName,()=>T[!c.OutputResApplies?"outputResBilinear":c.Mode=="window"?"outputResWindow":"outputResHelp"],()=>c.OutputResApplies);
   Choice(p,"filter",Settings.Filters,()=>c.Filter,v=>c.Filter=v,v=>v=="fsr"?"FSR 1.0":v=="lanczos"?"Lanczos":T["bilinear"],()=>T["filter_"+c.Filter]);
   Slider(p,"sharpness",10,()=>c.Filter=="fsr"?c.Sharpness:0,v=>c.Sharpness=v,()=>c.Filter!="fsr"||c.Sharpness==0?T["off"]:c.Sharpness+" %",()=>T["sharpnessHelp"],()=>c.Filter=="fsr");
   Choice(p,"format",new[]{"4:3","16:9"},()=>c.Aspect,v=>c.Aspect=v,v=>T[v=="4:3"?"original43":"wide169"],()=>T[c.Aspect=="4:3"?"format43":"format169"]);
   Heading(p,T["display"]);
   Choice(p,"mode",new[]{"borderless","window"},()=>c.Mode,v=>c.Mode=v,v=>T[v=="window"?"window":"fullscreen"],()=>T["fullscreenHelp"]);
   Choice(p,"monitorPick",names,()=>names.Contains(c.Display)?c.Display:"",v=>c.Display=v,v=>{if(v=="")return T["mainScreen"];int i=screens.FindIndex(s=>s.Name==v);return (i+1)+" · "+screens[i].Width+"×"+screens[i].Height;},()=>screens.Count==1?T["oneScreen"]:"",null);
   Toggle(p,"vsync",()=>c.VSync,v=>c.VSync=v,()=>T[c.VSync?"vsyncOn":"vsyncOff"]);
   Choice(p,"backend",Settings.Backends,()=>c.Backend,v=>c.Backend=v,ApiName,()=>T["backendHelp"]);}
  void PageSystem(StackPanel p){var c=Store.Config;
   Heading(p,T["sound"]);Slider(p,"volume",5,()=>c.Volume,v=>c.Volume=v,()=>c.Volume==0?T["mute"]:c.Volume+" %");
   Heading(p,T["info"]);Choice(p,"perf",Settings.Monitors,()=>c.Monitor,v=>c.Monitor=v,v=>T["perf_"+v],()=>T["perf_"+c.Monitor+"_help"]);
   Heading(p,"Launcher");Choice(p,"language",Localizer.Languages.Select(x=>x.Code).ToArray(),()=>T.Language,v=>{c.Language=v;T.Load(v);SaveNow();Window.Dispatcher.BeginInvoke(new Action(()=>{Build();Window.UpdateLayout();var r=Rows.FirstOrDefault(x=>x.Id=="language");if(r!=null)r.Focus();}));},v=>Localizer.Languages.First(x=>x.Code==v).Name);
   Command(p,"defaults",()=>Choose(T["defaults"],T["defaultsConfirm"],new Pick(T["reset"],()=>{c.Reset();SaveNow();Reopen();}),new Pick(T["cancel"],null)),()=>T["reset"],()=>T["defaultsHelp"]);
   Command(p,"report",()=>{var zip=Store.Export();Choose(T["report"],T["diagnosticDone"]+"\n"+Path.GetFileName(zip),new Pick(T["openFolder"],()=>OpenPath(Path.GetDirectoryName(zip))),new Pick(T["close"],null));},()=>T["create"],()=>T["reportHelp"]);}
  void PageControls(StackPanel p){var c=Store.Config;var me=c.Players[player];var other=c.Players[1-player];
   Choice(p,"player",new[]{"0","1"},()=>player.ToString(),v=>{player=int.Parse(v);Window.Dispatcher.BeginInvoke(new Action(Reopen));},v=>T[v=="0"?"player1":"player2"]);
   Choice(p,"gamepad",new[]{"0","1","2"},()=>me.Pad.ToString(),v=>{int n=int.Parse(v);if(n!=0&&other.Pad==n)other.Pad=me.Pad;me.Pad=n;},v=>v=="0"?T["none"]:T["gamepadN"]+" "+v,()=>{if(me.Pad==0)return "";var n=Pads==null?null:Pads.Name(me.Pad-1);return n??T["notConnected"];});
   Toggle(p,"keyboard",()=>me.Keyboard,v=>me.Keyboard=v,()=>me.Keyboard&&other.Keyboard?T["keyboardBoth"]:"");
   Heading(p,T["buttons"]);
   var g=new System.Windows.Controls.Primitives.UniformGrid{Columns=2};KeyboardNavigation.SetDirectionalNavigation(g,KeyboardNavigationMode.Continue);
   foreach(var bit in PlayerInput.Shown){int n=bit;var d=new Grid{Margin=new Thickness(0,0,10,5)};d.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(66)});d.ColumnDefinitions.Add(new ColumnDefinition());d.ColumnDefinitions.Add(new ColumnDefinition{Width=new GridLength(84)});
    var s=Text(PlayerInput.Symbols[n],n==0||n==3?12.5:18,Text1);s.VerticalAlignment=VerticalAlignment.Center;s.TextAlignment=TextAlignment.Center;d.Children.Add(s);
    var k=Bind(KeyNames.Name(me.Keys[n]),me.Keyboard,"key"+n,()=>AskKey(me,n));Grid.SetColumn(k,1);d.Children.Add(k);var b=Bind(ButtonNames.Name(me.Buttons[n]),me.Pad!=0,"pad"+n,()=>AskButton(me,n));Grid.SetColumn(b,2);d.Children.Add(b);
    System.Windows.Automation.AutomationProperties.SetName(k,PlayerInput.Symbols[n]+" "+T["keyboard"]+": "+k.Content);System.Windows.Automation.AutomationProperties.SetName(b,PlayerInput.Symbols[n]+" "+T["gamepad"]+": "+b.Content);g.Children.Add(d);}
   p.Children.Add(g);var help=Text(T["bindHelp"],12.5);help.Margin=new Thickness(4,2,0,4);p.Children.Add(help);
   Command(p,"resetButtons",()=>{var d=PlayerInput.Default(player);me.Keys=d.Keys;me.Buttons=d.Buttons;SaveNow();Reopen();},()=>T["reset"]);
   Heading(p,"IronMenu");Choice(p,"menuPad",IronMenu.PadCombos,()=>c.MenuPad,v=>c.MenuPad=v,v=>v=="off"?T["menuEsc"]:v=="selectstart"?"Select + Start":"L3 + R3",()=>T["menuPadHelp"]);
   Heading(p,T["feel"]);Toggle(p,"stickDpad",()=>c.StickDpad,v=>c.StickDpad=v,()=>T["stickHelp"]);
   Toggle(p,"rumble",()=>c.Rumble,v=>{c.Rumble=v;if(v&&Pads!=null)Pads.Buzz();},()=>T["rumbleHelp"]);}
  Button Bind(string text,bool on,string id,Action a){var b=new Button{Content=text,Tag=id,FontSize=13.5,Padding=new Thickness(6,3,6,3),MinHeight=36,Margin=new Thickness(0,0,6,0),Background=B(Panel),IsEnabled=on};b.Click+=(s,e)=>Guard(a);return b;}
  void Rebind(string tag){SaveNow();Open(PageId);Window.UpdateLayout();var b=Tree<Button>(body).FirstOrDefault(x=>(x.Tag as string)==tag);if(b!=null)b.Focus();}
  public void AskKey(PlayerInput me,int bit){
   Choose(PlayerInput.Symbols[bit],T["pressKey"],new Pick(T["cancel"],null));captureKey=key=>{if(key==Key.Escape){CloseDialog();return true;}int code=KeyNames.FromKey(key);if(code==0||key==Key.F9||key==Key.F11)return true;me.SetKey(bit,code);var o=Store.Config.Players[1-player];int clash=Array.IndexOf(o.Keys,code);if(clash>=0&&o.Keyboard)o.Keys[clash]=0;CloseDialog();Rebind("key"+bit);return true;};}
  public void AskButton(PlayerInput me,int bit){
   if(Pads==null||Pads.Name(me.Pad-1)==null){Message(T["gamepad"],T["connectFirst"]);return;}
   int waited=0;bool released=false;Choose(PlayerInput.Symbols[bit],T["pressButton"],new Pick(T["cancel"],null));
   capturePad=ticks=>{int b=Pads.Pressed(me.Pad-1);if(b<0)released=true;else if(released){me.SetButton(bit,b);CloseDialog();Rebind("pad"+bit);WaitRelease();return true;}if(++waited>160){CloseDialog();return true;}return true;};}
  void WaitRelease(){for(int i=0;i<held.Length;i++)held[i]=true;}
  void PageSaves(StackPanel p){var c=Store.Config;var list=Service.Backups();
   Heading(p,T["card"]);Command(p,"backupNow",()=>{if(Running()){Message(T["backupNow"],T["gameRunning"]);return;}Service.ManualBackup(c.Card);Reopen();},()=>T["create"],()=>String.IsNullOrEmpty(c.Card)?"":Path.GetFileName(c.Card));
   Command(p,"savesFolder",()=>OpenPath(Path.Combine(Store.Root,"Saves")),()=>T["open"]);
   var note=Text(T["savesNote"],12.5);note.Margin=new Thickness(4,4,0,0);p.Children.Add(note);
   Heading(p,T["backups"]+" ("+list.Count+")");if(list.Count==0){var none=Text(T["noBackups"],13.5);none.Margin=new Thickness(4,0,0,0);p.Children.Add(none);}
   foreach(var b in list){var item=b;Command(p,"backup:"+Path.GetFileName(b.Path),()=>Choose(Date(item.When),T["restoreHelp"],new Pick(T["restore"],()=>{if(Running()){Message(T["restore"],T["gameRunning"]);return;}Service.Restore(item.Path);Open("saves");FocusFirst();Message(T["restore"],T["restored"]);}),new Pick(T["delete"],()=>Choose(T["delete"],T["deleteConfirm"]+"\n"+Date(item.When),new Pick(T["cancel"],null),new Pick(T["delete"],()=>{Service.DeleteBackup(item.Path);Open("saves");FocusFirst();}))),new Pick(T["cancel"],null)),()=>T["manage"],()=>T[item.Manual?"manualCopy":"autoCopy"],Date(b.When));}}
  string Date(DateTime d){return d.ToString(T.Language=="es"?"d MMM yyyy · HH:mm":"MMM d, yyyy · HH:mm",new CultureInfo(T.Language=="es"?"es-ES":"en-US"));}
  void PageCheats(StackPanel p){var c=Store.Config;Heading(p,"IronCheats");
   Toggle(p,"cheatsEnable",()=>c.Cheats,v=>c.Cheats=v,()=>T["cheatsCard"]);
   Toggle(p,"cheatLife1",()=>c.CheatLifeP1,v=>c.CheatLifeP1=v,null,()=>c.Cheats);Toggle(p,"cheatLife2",()=>c.CheatLifeP2,v=>c.CheatLifeP2=v,null,()=>c.Cheats);
   Toggle(p,"cheatKo",()=>c.CheatKo,v=>c.CheatKo=v,()=>T[c.KoApplies?"cheatKoHelp":"cheatVsLife2"],()=>c.Cheats&&c.KoApplies);
   Choice(p,"cheatDamage",Settings.Damages,()=>c.CheatDamage.ToString(),v=>c.CheatDamage=int.Parse(v),v=>"x"+v,()=>T[!c.KoApplies?"cheatVsLife2":!c.DamageApplies?"cheatVsKo":"cheatDamageHelp"],()=>c.Cheats&&c.DamageApplies);
   Heading(p,T["cheatUnlocks"]);Toggle(p,"cheatCharacters",()=>c.CheatCharacters,v=>c.CheatCharacters=v,null,()=>c.Cheats);Toggle(p,"cheatBowl",()=>c.CheatBowl,v=>c.CheatBowl=v,null,()=>c.Cheats);Toggle(p,"cheatVideos",()=>c.CheatVideos,v=>c.CheatVideos=v,()=>T["cheatVideosHelp"],()=>c.Cheats);}
  void PageAbout(StackPanel p){
   var t=Text("Tekken Tag Tournament Native Recomp "+Product.Version,19,Text1);t.FontWeight=FontWeights.SemiBold;p.Children.Add(t);Para(p,T["description"]);
   Heading(p,T["updates"]);if(RecompLauncherIntegration.Managed)Para(p,T["updatesManaged"]);
   else{Command(p,"updateCheck",CheckUpdates,()=>T["check"],()=>T["updateHelp"]);Toggle(p,"autoUpdate",()=>Store.Config.AutoUpdate,v=>Store.Config.AutoUpdate=v,()=>T["autoUpdateHelp"]);}
   Heading(p,T["project"]);Command(p,"repository",()=>OpenPath(Updating.Official.Page),()=>T["open"]);
   Command(p,"documentation",()=>OpenPath(Path.Combine(Workspace,T.Language=="es"?"README_ES.md":"README.md")),()=>T["open"]);Command(p,"licenses",()=>OpenPath(Path.Combine(Workspace,"LICENSES")),()=>T["open"]);
   Heading(p,T["credits"]);Para(p,T["creditsText"]);Heading(p,T["knownIssues"]);Para(p,T["issuesText"]);}
  static void Para(Panel p,string s){var t=Text(s,13.5);t.Margin=new Thickness(4,2,0,10);p.Children.Add(t);}
  // ---- Actualizaciones: consultar, ensenar las novedades y, solo si se acepta, abrir IronUpdater
  async void CheckUpdates(){Message(T["updateCheck"],T["consulting"]);var asked=dialog;try{var r=await Task.Run(()=>Updating.Check());Newer=r;if(dialog!=asked)return;
    if(r==null)Message(T["updateCheck"],T["upToDate"].Replace("{v}",Product.Version));else OfferUpdate(r);
   }catch(Exception ex){if(dialog==asked)UpdateFailed(ex);}}
  // La comprobacion al abrir no interrumpe: si hay algo, aparece una fila en Jugar; si falla, no dice nada.
  public async Task AutoCheck(){try{Newer=await Task.Run(()=>Updating.Check());}catch(Exception ex){Store.Event("errors",ex.GetType().Name);}if(Newer!=null&&PageId=="play"&&dialog==null&&!busy){bool sideFocus=InSide(),first=!(Keyboard.FocusedElement is Row);Reopen();if(!sideFocus&&first)FocusFirst();}}
  public void OfferUpdate(IronUpdater.Release r){var notes=r.Notes(T.Language=="es"?"es":"en");
   Choose(T["newVersion"]+": v"+r.Version.Text,T["installedVersion"]+": v"+Product.Version+"     "+T["downloadSize"]+": "+(r.Zip.Size/1048576.0).ToString("0.0")+" MB\n"+T["updateSafe"]+"\n\n"+(notes==""?T["noNotes"]:notes),new Pick(T["updateNow"],()=>StartUpdate(r)),new Pick(T["later"],null));}
  void StartUpdate(IronUpdater.Release r){if(busy)return;if(Running()){Message(T["newVersion"],T["gameRunning"]);return;}
   try{SaveNow();Updating.At(Workspace).Prepare(r.Zip.Size*2);Updating.Start(Workspace,Store.Root,T.Language,"--accept "+Service.Quote(r.Tag));}catch(Exception ex){UpdateFailed(ex);return;}Window.Close();}
  void UpdateFailed(Exception ex){try{Store.Event("errors",ex.GetType().Name);File.AppendAllText(Path.Combine(Store.Root,"Logs","details.log"),DateTime.UtcNow.ToString("o")+" "+ex+Environment.NewLine);}catch{}IronUpdater.Texts.Lang=T.Language;Message(T["updateCheck"],IronUpdater.Texts.Of(ex));}

  // ---- Dialogos dentro de la ventana (se manejan con mando) ----------------------------------------------------------------
  public sealed class Pick{public string Label;public Action Run;public Pick(string l,Action r){Label=l;Run=r;}}
  public void Choose(string title,string text,params Pick[] picks){if(dialog!=null)CloseDialog();before=Keyboard.FocusedElement as UIElement;
   var p=new StackPanel{Width=520};var h=Text(title,20,Text1);h.FontWeight=FontWeights.SemiBold;p.Children.Add(h);var t=Text(text,14.5,"#C9CAD2");if(text.Length>420){dialogText=new ScrollViewer{Content=t,MaxHeight=250,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,Focusable=false,Margin=new Thickness(0,8,0,16)};t.Margin=new Thickness(0,0,12,0);p.Children.Add(dialogText);}else{t.Margin=new Thickness(0,8,0,16);p.Children.Add(t);}
   Panel line=picks.Length>4?(Panel)new StackPanel():new WrapPanel();foreach(var x in picks){var pick=x;var b=Btn(x.Label,()=>{CloseDialog();if(pick.Run!=null)pick.Run();},x==picks[0]&&x.Run!=null);b.Margin=new Thickness(0,0,8,8);if(picks.Length>4)b.HorizontalContentAlignment=HorizontalAlignment.Left;line.Children.Add(b);}
   p.Children.Add(picks.Length>4?new ScrollViewer{Content=line,MaxHeight=300,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,Focusable=false}:(UIElement)line);
   dialog=new Border{Background=B("#D00A0B0E"),Child=new Border{Child=p,Background=B("#1B1C23"),BorderBrush=B("#3A3B46"),BorderThickness=new Thickness(1),CornerRadius=new CornerRadius(10),Padding=new Thickness(26,22,18,14),HorizontalAlignment=HorizontalAlignment.Center,VerticalAlignment=VerticalAlignment.Center,LayoutTransform=zoom}};
   KeyboardNavigation.SetDirectionalNavigation(dialog,KeyboardNavigationMode.Contained);KeyboardNavigation.SetTabNavigation(dialog,KeyboardNavigationMode.Cycle);layers.Children.Add(dialog);root.IsEnabled=false;Window.UpdateLayout();((UIElement)line.Children[0]).Focus();}
  public void Message(string title,string text){Choose(title,text,new Pick(T["close"],null));}
  public void CloseDialog(){captureKey=null;capturePad=null;if(dialog==null)return;layers.Children.Remove(dialog);dialog=null;dialogText=null;root.IsEnabled=true;if(before!=null&&before.IsVisible)before.Focus();else FocusFirst();}
  void Error(Exception ex,string key){bool logged=true;try{Store.Event("errors",ex.GetType().Name);File.AppendAllText(Path.Combine(Store.Root,"Logs","details.log"),DateTime.UtcNow.ToString("o")+" "+ex+Environment.NewLine);}catch{logged=false;}Message(T["errorTitle"],T[key]+(logged?"":"\n"+T["logUnavailable"]));}

  // ---- Teclado y mando: las mismas ocho ordenes ------------------------------------------------------------------------------
  public static IEnumerable<X> Tree<X>(DependencyObject o) where X:DependencyObject{if(o==null)yield break;for(int i=0;i<VisualTreeHelper.GetChildrenCount(o);i++){var c=VisualTreeHelper.GetChild(o,i);var x=c as X;if(x!=null)yield return x;foreach(var y in Tree<X>(c))yield return y;}}
  void FocusSide(){foreach(Button x in side.Children)if((string)x.Tag==PageId)x.Focus();}
  public void FocusFirst(){Window.UpdateLayout();var b=Tree<Button>(body).FirstOrDefault(x=>x.IsEnabled&&x.IsVisible);if(b!=null)b.Focus();else FocusSide();}
  bool InSide(){var f=Keyboard.FocusedElement as Button;return f!=null&&side.Children.Contains(f);}
  bool KeyPressed(Key k,bool again){
   if(captureKey!=null)return again||captureKey(k);
   switch(k){case Key.Up:return Do(Nav.Up);case Key.Down:return Do(Nav.Down);case Key.Left:return Do(Nav.Left);case Key.Right:return Do(Nav.Right);case Key.Enter:case Key.Space:return again||Do(Nav.Accept);case Key.Escape:case Key.Back:return again||Do(Nav.Back);case Key.PageUp:return Do(Nav.PrevPage);case Key.PageDown:return Do(Nav.NextPage);}return false;}
  public bool Do(Nav n){
   var f=Keyboard.FocusedElement as UIElement;
   if(dialog!=null){if(n==Nav.Back){CloseDialog();return true;}if(n==Nav.Accept){Press(f);return true;}if(dialogText!=null&&(n==Nav.Up||n==Nav.Down)){dialogText.ScrollToVerticalOffset(dialogText.VerticalOffset+(n==Nav.Up?-50:50));return true;}if(n<=Nav.Right&&f!=null)f.MoveFocus(new TraversalRequest(n==Nav.Up||n==Nav.Left?FocusNavigationDirection.Previous:FocusNavigationDirection.Next));return true;}
   if(n==Nav.PrevPage||n==Nav.NextPage){var ids=side.Children.Cast<Button>().Select(x=>(string)x.Tag).ToList();int i=ids.IndexOf(PageId)+(n==Nav.NextPage?1:-1);Open(ids[(i+ids.Count)%ids.Count]);FocusFirst();return true;}
   if(f==null||!(f is Button)){FocusFirst();return true;}
   if(InSide()){if(n==Nav.Right||n==Nav.Accept){var id=(string)((Button)f).Tag;if(id!=PageId)Open(id);FocusFirst();}else if(n==Nav.Up||n==Nav.Down){int i=side.Children.IndexOf(f)+(n==Nav.Down?1:-1);if(i>=0&&i<side.Children.Count){var next=(Button)side.Children[i];Open((string)next.Tag);next.Focus();}}return true;}
   if(n==Nav.Back){FocusSide();return true;}if(n==Nav.Accept){Press(f);return true;}
   var row=f as Row;if(row!=null&&row.Adjust!=null&&(n==Nav.Left||n==Nav.Right)){Guard(()=>Change(row,n==Nav.Left?-1:1));return true;}
   bool moved=f.MoveFocus(new TraversalRequest(n==Nav.Up?FocusNavigationDirection.Up:n==Nav.Down?FocusNavigationDirection.Down:n==Nav.Left?FocusNavigationDirection.Left:FocusNavigationDirection.Right));
   var now=Keyboard.FocusedElement as FrameworkElement;if(n==Nav.Left&&(!moved||now==f))FocusSide();else if(now!=null)now.BringIntoView();return true;}
  static void Press(UIElement f){var b=f as Button;if(b!=null&&b.IsEnabled)b.RaiseEvent(new RoutedEventArgs(System.Windows.Controls.Primitives.ButtonBase.ClickEvent));}
  public void StartPads(){Pads=new Pads(Path.Combine(Workspace,"bin"));Pads.Update();if(!testMode){padTimer=new DispatcherTimer(DispatcherPriority.Input){Interval=TimeSpan.FromMilliseconds(30)};padTimer.Tick+=(s,e)=>PadTick();padTimer.Start();}Hints();}
  int lastCount=-1;
  public void PadTick(){if(Pads==null||!Pads.Available)return;Pads.Update();if(Pads.Count!=lastCount){lastCount=Pads.Count;Hints();if(PageId=="controls"&&dialog==null)Update();}
   if(!testMode&&!Window.IsActive){WaitRelease();return;}
   if(capturePad!=null){capturePad(0);return;}
   var now=new bool[8];for(int s=0;s<2;s++){int x=Pads.StickX(s),y=Pads.StickY(s);now[0]|=Pads.Down(s,11)||y<-18000;now[1]|=Pads.Down(s,12)||y>18000;now[2]|=Pads.Down(s,13)||x<-18000;now[3]|=Pads.Down(s,14)||x>18000;now[4]|=Pads.Down(s,0);now[5]|=Pads.Down(s,1);now[6]|=Pads.Down(s,9);now[7]|=Pads.Down(s,10);}
   for(int i=0;i<8;i++){if(!now[i]){held[i]=false;repeat[i]=0;continue;}bool fire=!held[i];held[i]=true;if(i<4&&++repeat[i]>13&&repeat[i]%4==0)fire=true;if(fire){Do((Nav)i);if(i>=4)break;}}}

  // ---- Acciones -------------------------------------------------------------------------------------------------------------
  public async Task Refresh(){State=GameStatus.Checking;if(PageId=="play")Open("play");State=await Task.Run(()=>Readiness.Inspect(Store,Workspace));Store.Event("rc2",State.ToString());if(PageId=="play"){bool sideFocus=InSide();Open("play");if(!sideFocus&&dialog==null)FocusFirst();else if(State==GameStatus.Ready&&dialog==null)FocusFirst();}}
  bool Running(){try{return new[]{"TekkenTag","TekkenTag-sse41"}.Any(n=>Process.GetProcessesByName(n).Any(p=>{try{return String.Equals(p.MainModule.FileName,Path.Combine(Workspace,"bin",n+".exe"),StringComparison.OrdinalIgnoreCase);}catch{return true;}}));}catch{return true;}}
  void PickIso(){var dlg=new OpenFileDialog{Title=T["selectIso"],Filter=T["isoFilter"]};if(dlg.ShowDialog(Window)==true)PrepareIso(dlg.FileName);}
  async void FindIso(){if(busy)return;busy=true;cancel=new CancellationTokenSource();var ct=cancel.Token;Open("play");stateText.Text=T["searching"];FocusFirst();List<string> found=null;var known=IsoPath();
   try{found=await Task.Run(()=>IsoFinder.Find(IsoFinder.Places(Workspace,known),4,TimeSpan.FromSeconds(25),ct));}catch(OperationCanceledException){}catch(Exception ex){Error(ex,"errorGeneric");}
   busy=false;cancel.Dispose();cancel=null;Open("play");FocusFirst();if(found==null)return;
   if(found.Count==0)Choose(T["findIso"],T["isoNotFound"],new Pick(T["pickIso"],PickIso),new Pick(T["cancel"],null));
   else Choose(T["isoFound"],T["isoFoundHelp"],found.Take(8).Select(f=>new Pick(Path.GetFileName(f)+"\n"+Path.GetDirectoryName(f),()=>PrepareIso(f))).Concat(new[]{new Pick(T["cancel"],null)}).ToArray());}
  async void PrepareIso(string file){
   if(busy)return;if(Running()){Message(T["selectIso"],T["gameRunning"]);return;}
   busy=true;cancel=new CancellationTokenSource();State=GameStatus.Compiling;Open("play");FocusFirst();string problem=null;Exception why=null;
   try{
    var name=Store.Config.InstallName;var target=Files.Child(Store.Root,name);
    // An incomplete/corrupt prior preparation is preserved in place; write a new managed folder.
    if(Directory.Exists(target)&&Directory.EnumerateFileSystemEntries(target).Any()){
     bool reusable=false;try{reusable=Files.Hash(Path.Combine(target,"resources","game.elf"))==Catalog.ElfHash;}catch{}if(!reusable){name="Installation-"+Guid.NewGuid().ToString("N").Substring(0,8);target=Files.Child(Store.Root,name);}
    }
    var ct=cancel.Token;await Task.Run(()=>Service.PrepareAll(file,target,Workspace,(value,building)=>Window.Dispatcher.BeginInvoke(new Action(()=>{if(bar==null||stateText==null||!busy)return;bar.IsIndeterminate=false;bar.Value=value;stateText.Text=T[building?"building":"progress"]+" · "+value+" %";})),ct));Store.Config.InstallName=name;Store.Save();State=await Task.Run(()=>Readiness.Inspect(Store,Workspace));
   }catch(OperationCanceledException){State=GameStatus.Incomplete;problem="canceled";}catch(RuntimeMissing){problem="vc";State=GameStatus.Incomplete;}catch(InvalidDataException ex){why=ex;problem="errorIso";State=GameStatus.Incompatible;}catch(Exception ex){why=ex;problem="errorPrepare";State=GameStatus.Recoverable;}finally{busy=false;cancel.Dispose();cancel=null;}
   Open("play");FocusFirst();if(why!=null)Error(why,problem);else if(problem=="vc")NeedRuntime();else if(problem!=null)Message(T["selectIso"],T[problem]);}
  public void NeedRuntime(){Choose(T["vcTitle"],T["vcHelp"],new Pick(T["vcOpen"],()=>OpenPath(Builder.RuntimeUrl)),new Pick(T["cancel"],null));}
  async void Play(){if(busy)return;if(Running()){Message(T["play"],T["gameRunning"]);return;}busy=true;State=GameStatus.Checking;Open("play");stateText.Text=T["starting"];Exception why=null;
   if(Pads!=null){if(padTimer!=null)padTimer.Stop();Pads.Dispose();}   // los mandos quedan libres para el juego
   try{Service.Relaunch=true;await Service.Launch(Workspace);Store.Event("rc2","started");}catch(Exception ex){why=ex;}
   busy=false;if(why==null){Window.Close();return;}StartPads();if(why is RuntimeMissing||why is EngineMissing){State=GameStatus.Incomplete;Open("play");FocusFirst();if(why is RuntimeMissing)NeedRuntime();return;}State=GameStatus.Recoverable;Open("play");FocusFirst();Error(why,"errorLaunch");}
  void OpenPath(string path){Guard(()=>{try{Process.Start(new ProcessStartInfo(path){UseShellExecute=true});}catch{if(File.Exists(path)&&Path.GetExtension(path)==".md")Process.Start(new ProcessStartInfo("notepad.exe",Service.Quote(path)){UseShellExecute=false});else throw;}});}
 }
 public static class Program {
  public static string FindWorkspace(){return AppDomain.CurrentDomain.BaseDirectory;}
  // Una actualizacion a medias se termina de deshacer antes que nada, incluso antes de leer los ajustes.
  static bool Unfinished(string[] args,string workspace,string root,out int code){code=0;if(RecompLauncherIntegration.Managed||args.Any(x=>x.Contains("test")||x.Contains("smoke")))return false;string lang=CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;int s=Updating.Startup(workspace,root,lang,args);if(s==0)return false;
   IronUpdater.Texts.Lang=lang=="es"?"es":"en";if(RecompLauncherIntegration.IsHeadless(args)){Console.Error.WriteLine(IronUpdater.Texts.T(s==1?"busy":"recoverFirst"));code=1;}else if(s==1)MessageBox.Show(IronUpdater.Texts.T("busy"),"IronUpdater",MessageBoxButton.OK,MessageBoxImage.Information);return true;}
  [STAThread]public static int Main(string[] args){var workspace=FindWorkspace();var root=Path.Combine(workspace,"datos");for(int i=0;i+1<args.Length;i++){if(args[i]=="--data-root")root=Path.GetFullPath(args[i+1]);if(args[i]=="--workspace")workspace=Path.GetFullPath(args[i+1]);}
   try{
    if(args.Contains("--ironupdater-check"))return Updating.SelfCheck(workspace);
    root=RecompLauncherIntegration.DataRoot(root);int code;if(Unfinished(args,workspace,root,out code))return code;
    if(RecompLauncherIntegration.IsHeadless(args))return RecompLauncherIntegration.Run(args,workspace,root);
    if(args.Contains("--ui-play-smoke"))return Rc2Tests.PlayAndClose(root,workspace);if(args.Contains("--self-test"))return Tests.Run(root,workspace);if(args.Contains("--engine-tests"))return Tests.EngineRuns(root,workspace);if(args.Contains("--rc2-tests"))return Rc2Tests.Run(root,workspace);
    Directory.CreateDirectory(Path.Combine(root,"Saves"));
    bool managed=RecompLauncherIntegration.Managed;var store=managed?RecompLauncherIntegration.Open(root,workspace):new Store(root);store.Config.EngineDirectory=Path.Combine(workspace,"bin");store.Config.Install=Files.Child(root,store.Config.InstallName);if(managed){if(!String.IsNullOrEmpty(store.Config.Card)&&File.Exists(Files.Child(root,"Saves/"+Path.GetFileName(store.Config.Card))))store.Config.Card=Files.Child(root,"Saves/"+Path.GetFileName(store.Config.Card));else if(String.IsNullOrEmpty(store.Config.Card))store.Config.Card=Cards.Resolve(null,root,true);}else store.Config.Card=Cards.Resolve(store.Config.Card,root,true);
    var mode=IronMenu.Mode(args);if(!args.Contains("--render-tests"))IronMenu.Import(store);
    var app=new Application();var shell=new Shell(store,workspace,args.Contains("--render-tests")){AutoPlay=mode==IronMenu.Restart,Updated=args.Contains("--ironupdater-done")};if(args.Contains("--render-tests"))return RenderTests.Run(shell,root);return app.Run(shell.Window);
   }catch(Exception ex){try{Directory.CreateDirectory(root);File.AppendAllText(Path.Combine(root,"startup-error.log"),ex+Environment.NewLine);}catch{}if(args.Any(x=>x.Contains("tests")||x=="--self-test"))return 1;if(RecompLauncherIntegration.IsHeadless(args)){Console.Error.WriteLine(ex.Message);return 1;}MessageBox.Show(CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="es"?"No se puede abrir el launcher. Comprueba los archivos y el registro local.":"Cannot open the launcher. Check the package files and local log.","Tekken Tag Tournament Native Recomp");return 1;}
  }
 }
}
