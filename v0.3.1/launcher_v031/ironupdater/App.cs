// SPDX-License-Identifier: MIT
// Ventana de IronUpdater y arranque. Se copia a <instalacion>\.ironupdater\run y trabaja desde alli, para poder sustituirse a si mismo.
//   IronUpdater.exe                         busca, muestra las novedades y pregunta
//   --accept vX.Y.Z                         el usuario ya dijo que si en el launcher a esa version (si aparece otra, se pregunta)
//   --recover                               deshace una instalacion a medias
//   --wait <pid>  --lang es|en  --quiet     espera a ese programa; idioma; sin ventana (codigo de salida: 0 bien, 1 fallo, 2 nada que instalar)
//   (con --quiet, el resultado solo lo da la copia: lanzar .ironupdater\run\IronUpdater.exe --target <instalacion>)
//   -- <argumentos>                         se devuelven tal cual al launcher al volver a abrirlo
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
[assembly: AssemblyTitle("IronUpdater")]
[assembly: AssemblyProduct("IronUpdater")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]
[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8",FrameworkDisplayName=".NET Framework 4.8")]

namespace IronUpdater {
 public sealed class Options {
  public string Target,Accept;public bool Quiet,Recover;public int Wait,After;public string[] Pass=new string[0];
  public static Options Parse(string[] a){var o=new Options();for(int i=0;i<a.Length;i++){Func<string> next=()=>{if(++i>=a.Length)throw new ArgumentException("missing value");return a[i];};
    if(a[i]=="--"){o.Pass=a.Skip(i+1).ToArray();break;}
    if(a[i]=="--target")o.Target=next();else if(a[i]=="--accept")o.Accept=next();else if(a[i]=="--wait")o.Wait=int.Parse(next());else if(a[i]=="--after")o.After=int.Parse(next());else if(a[i]=="--lang")Texts.Lang=next()=="es"?"es":"en";else if(a[i]=="--quiet")o.Quiet=true;else if(a[i]=="--recover")o.Recover=true;else throw new ArgumentException("unknown option");}
   return o;}
 }

 public static class Program {
  public static string Quote(string s){if(s!=""&&!s.Any(c=>c==' '||c=='\t'||c=='"'))return s;var b=new System.Text.StringBuilder("\"");int n=0;foreach(var c in s){if(c=='\\'){n++;continue;}b.Append('\\',c=='"'?n*2+1:n);n=0;b.Append(c);}return b.Append('\\',n*2).Append('"').ToString();}
  [STAThread] public static int Main(string[] args){
   Texts.Lang=System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName=="es"?"es":"en";Options o;try{o=Options.Parse(args);}catch(Exception){return 3;}
   var me=Assembly.GetExecutingAssembly().Location;var here=Path.GetDirectoryName(me);bool moved=here.EndsWith("\\"+Installation.WorkName+"\\run",StringComparison.OrdinalIgnoreCase);
   try{
    var product=Product.Load();var inst=new Installation(product,o.Target??(moved?Path.GetDirectoryName(Path.GetDirectoryName(here)):here));
    if(!moved||!here.StartsWith(inst.Work,StringComparison.OrdinalIgnoreCase)){   // desde la instalacion: seguir desde la copia
     if(inst.Busy())throw new UpdateException("busy","another updater is running");if(!inst.Pending)inst.Installed();inst.Prepare(1<<20);var run=Path.Combine(inst.Work,"run");Directory.CreateDirectory(run);var to=Path.Combine(run,"IronUpdater.exe");
     try{File.Copy(me,to,true);}catch(IOException){if(!File.Exists(to)||Sums.Of(to)!=Sums.Of(me))throw;}
     var rest=args.ToList();if(o.Target==null)rest.InsertRange(0,new[]{"--target",inst.Root});if(!args.Contains("--lang"))rest.InsertRange(0,new[]{"--lang",Texts.Lang});
     rest.InsertRange(0,new[]{"--after",Process.GetCurrentProcess().Id.ToString()});
     Process.Start(new ProcessStartInfo(to,String.Join(" ",rest.Select(Quote))){UseShellExecute=false,WorkingDirectory=inst.Work}).Dispose();return 0;}   // sin esperar: este ejecutable tambien se va a sustituir
    WaitFor(o.After);
    bool first;using(new Mutex(true,inst.MutexName,out first)){if(!first)throw new UpdateException("busy","another updater is running");
     return o.Quiet?Silent(inst,o):new Application().Run(new Face(inst,o).Window);}
   }catch(Exception x){if(o.Quiet){Console.Error.WriteLine(x.Message);return 1;}MessageBox.Show(Texts.Of(x),"IronUpdater",MessageBoxButton.OK,MessageBoxImage.Information);return 1;}
  }
  public static void WaitFor(int pid){if(pid<=0)return;try{using(var p=Process.GetProcessById(pid))if(!p.WaitForExit(30000))throw new UpdateException("inUse","the launcher is still open");}catch(ArgumentException){}catch(InvalidOperationException){}}
  public static void Reopen(Installation i,Options o,string extra){Process.Start(new ProcessStartInfo(Path.Combine(i.Root,i.P.Launcher),String.Join(" ",(extra==null?new string[0]:new[]{extra,Process.GetCurrentProcess().Id.ToString()}).Concat(o.Pass).Select(Quote))){UseShellExecute=false,WorkingDirectory=i.Root}).Dispose();}
  static int Silent(Installation i,Options o){
   try{WaitFor(o.Wait);if(i.Pending||o.Recover){Console.WriteLine("recovered "+i.Recover());if(o.Recover)return 0;}
    var r=Catalog.Check(i.P,i.Installed(),CancellationToken.None);if(r==null||o.Accept!=null&&o.Accept!=r.Tag){Console.WriteLine("nothing to install");return 2;}
    i.Install(i.Unpack(i.Download(r,p=>{},CancellationToken.None),r.Version,p=>{},CancellationToken.None),r.Version,p=>{});Console.WriteLine("installed "+r.Version.Text);return 0;
   }catch(Exception x){i.Log("error: "+x);i.Clean();var u=x as UpdateException;Console.Error.WriteLine((u==null?"unknown":u.Key)+" "+x.Message);return 1;}}
 }

 public sealed class Face {
  public readonly Window Window;readonly Installation inst;readonly Options opt;
  readonly TextBlock title=Text("",22,"#F4F4F6"),info=Text("",15,"#A6A7B0"),detail=Text("",13.5,"#85868F");readonly TextBlock notes=Text("",14.5,"#D5D6DD");readonly Border bar=new Border{Height=8,CornerRadius=new CornerRadius(4),Background=B("#D42A40"),HorizontalAlignment=HorizontalAlignment.Left};
  readonly Border track,notesBox;readonly ScrollViewer scroll;readonly StackPanel buttons=new StackPanel{Orientation=Orientation.Horizontal,HorizontalAlignment=HorizontalAlignment.Right};
  readonly ScaleTransform zoom=new ScaleTransform(1,1);CancellationTokenSource cancel;bool locked;double part;ushort padWas=0xFFFF;Release release;
  static Brush B(string c){return (Brush)new BrushConverter().ConvertFromString(c);}
  static TextBlock Text(string s,double size,string color){return new TextBlock{Text=s,FontSize=size,Foreground=B(color),TextWrapping=TextWrapping.Wrap};}
  static string T(string k){return Texts.T(k);}
  public Face(Installation i,Options o){inst=i;opt=o;title.FontWeight=FontWeights.SemiBold;info.Margin=new Thickness(0,6,0,0);detail.Margin=new Thickness(0,8,0,0);
   var work=SystemParameters.WorkArea;Window=new Window{Title=i.P.Name+" — IronUpdater",Width=Math.Min(760,work.Width-24),Height=Math.Min(520,work.Height-24),MinWidth=480,MinHeight=340,WindowStartupLocation=WindowStartupLocation.CenterScreen,Background=B("#0E0F13"),FontFamily=new FontFamily("Segoe UI"),UseLayoutRounding=true};
   TextOptions.SetTextFormattingMode(Window,TextFormattingMode.Ideal);using(var icon=Assembly.GetExecutingAssembly().GetManifestResourceStream("icon.ico"))if(icon!=null)Window.Icon=BitmapFrame.Create(icon,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
   var brand=Text(i.P.Name.ToUpperInvariant()+"  ·  IRONUPDATER",12,"#FF5A6E");brand.FontWeight=FontWeights.SemiBold;brand.Margin=new Thickness(0,0,0,12);
   track=new Border{Height=8,CornerRadius=new CornerRadius(4),Background=B("#2A2B34"),Child=bar,Margin=new Thickness(0,18,0,0)};track.SizeChanged+=(s,e)=>Bar(part);
   scroll=new ScrollViewer{Content=notes,VerticalScrollBarVisibility=ScrollBarVisibility.Auto,Focusable=false};notesBox=new Border{Child=scroll,Background=B("#17181E"),CornerRadius=new CornerRadius(8),Padding=new Thickness(16,12,10,12),Margin=new Thickness(0,14,0,0)};
   var top=new StackPanel();foreach(UIElement x in new UIElement[]{brand,title,info,track,detail})top.Children.Add(x);DockPanel.SetDock(top,Dock.Top);buttons.Margin=new Thickness(0,16,0,0);DockPanel.SetDock(buttons,Dock.Bottom);
   var root=new DockPanel{Margin=new Thickness(28,22,28,20),LayoutTransform=zoom,LastChildFill=true};root.Children.Add(top);root.Children.Add(buttons);root.Children.Add(notesBox);Window.Content=root;
   Window.SizeChanged+=(s,e)=>{var z=Math.Max(0.8,Math.Min(2.4,Math.Min(e.NewSize.Width/760,e.NewSize.Height/520)));zoom.ScaleX=zoom.ScaleY=z;};
   Window.Closing+=(s,e)=>{if(locked)e.Cancel=true;else if(cancel!=null)cancel.Cancel();};
   Window.PreviewKeyDown+=(s,e)=>{if(e.Key==Key.Escape){Back();e.Handled=true;}else if(e.Key==Key.Up||e.Key==Key.Down){Scroll(e.Key==Key.Up);e.Handled=true;}else if(e.Key==Key.Left||e.Key==Key.Right){Move(e.Key==Key.Right);e.Handled=true;}};
   var timer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(40)};timer.Tick+=(s,e)=>Pad();Window.Loaded+=async(s,e)=>{timer.Start();await Go(opt.Accept);};Window.Closed+=(s,e)=>timer.Stop();}

  // ---- Pantallas
  public void Show(string head,string sub,string small,double progress,string text,params Tuple<string,Action>[] picks){title.Text=head;info.Text=sub;info.Visibility=sub==""?Visibility.Collapsed:Visibility.Visible;detail.Text=small;detail.Visibility=small==""?Visibility.Collapsed:Visibility.Visible;
   track.Visibility=progress<0?Visibility.Collapsed:Visibility.Visible;Bar(progress);notes.Text=text??"";notesBox.Visibility=text==null?Visibility.Hidden:Visibility.Visible;scroll.ScrollToTop();buttons.Children.Clear();
   foreach(var x in picks){var act=x.Item2;var b=new Button{Content=x.Item1,FontSize=15.5,MinWidth=130,MinHeight=42,Padding=new Thickness(18,6,18,6),Margin=new Thickness(10,0,0,0),Foreground=B("#F4F4F6"),Background=B(x==picks[0]?"#BF2033":"#2A2B34"),BorderThickness=new Thickness(2),BorderBrush=Brushes.Transparent,Template=Shape(),FocusVisualStyle=null};b.GotKeyboardFocus+=(s,e)=>b.BorderBrush=B("#FFB3BD");b.LostKeyboardFocus+=(s,e)=>b.BorderBrush=Brushes.Transparent;b.Click+=(s,e)=>act();System.Windows.Automation.AutomationProperties.SetName(b,x.Item1);buttons.Children.Add(b);}
   if(buttons.Children.Count>0){Window.UpdateLayout();((Button)buttons.Children[0]).Focus();}}
  static ControlTemplate Shape(){return (ControlTemplate)System.Windows.Markup.XamlReader.Parse("<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='Button'><Border Background='{TemplateBinding Background}' BorderBrush='{TemplateBinding BorderBrush}' BorderThickness='{TemplateBinding BorderThickness}' CornerRadius='7' Padding='{TemplateBinding Padding}'><ContentPresenter HorizontalAlignment='Center' VerticalAlignment='Center'/></Border></ControlTemplate>");}
  static Tuple<string,Action> P(string key,Action a){return Tuple.Create(T(key),a);}
  void Bar(double v){part=v;if(v>=0&&track.ActualWidth>0)bar.Width=track.ActualWidth*Math.Min(1,v);}
  void Progress(string key,double v,long size){Window.Dispatcher.BeginInvoke(new Action(()=>{if(title.Text!=T(key))return;Bar(v);detail.Text=(int)(v*100)+" %"+(size>0?"  ·  "+Mb((long)(v*size))+" / "+Mb(size):"");}));}
  static string Mb(long b){return (b/1048576.0).ToString("0.0")+" MB";}
  public void Offer(Release r,string installed){Show(T("found"),T("installed")+": v"+installed+"     "+T("new")+": v"+r.Version.Text+"     "+T("download")+": "+Mb(r.Zip.Size),T("safe"),-1,r.Notes(Texts.Lang)==""?T("noNews"):r.Notes(Texts.Lang),P("update",async()=>await Do()),P("cancel",Leave));}
  void Fail(Exception x){inst.Log("error: "+x);locked=false;var u=x as UpdateException;if(u!=null&&u.Key=="canceled"){Leave();return;}
   bool lost=u!=null&&u.Key=="recoverFailed";Show(T("failed"),Texts.Of(x),lost?"":T("same"),-1,null,lost?new[]{P("retry",async()=>await Go(null)),P("close",Close)}:new[]{P("retry",async()=>await Go(null)),P("open",Leave)});}
  void Close(){Window.Close();}
  void Leave(){try{inst.Clean();if(inst.Running().Length==0)Program.Reopen(inst,opt,null);}catch(Exception x){inst.Log("reopen: "+x);}Close();}
  void Back(){if(locked)return;if(cancel!=null){cancel.Cancel();return;}if(buttons.Children.Count>0)Press((Button)buttons.Children[buttons.Children.Count-1]);}

  // ---- Trabajo
  async Task Go(string accepted){try{
    if(inst.Pending||opt.Recover){opt.Recover=false;locked=true;Show(T("recovering"),T("dontClose"),"",-1,null);var v=await Task.Run(()=>{Program.WaitFor(opt.Wait);return inst.Recover();});locked=false;Show(T("title"),v==null?T("none"):T("recovered")+" "+v+".",T("safe"),-1,null,P("open",Leave));return;}
    cancel=new CancellationTokenSource();var ct=cancel.Token;Show(T("checking"),"","",-1,null,P("cancel",Back));
    var installed=inst.Installed().Text;release=await Task.Run(()=>Catalog.Check(inst.P,inst.Installed(),ct));cancel=null;
    if(release==null){Show(T("none"),T("installed")+": v"+installed,"",-1,null,P("open",Leave));return;}
    if(accepted!=null&&accepted==release.Tag)await Do();else Offer(release,installed);
   }catch(Exception x){cancel=null;Fail(x);}}
  async Task Do(){try{var r=release;cancel=new CancellationTokenSource();var ct=cancel.Token;var to="v"+inst.Installed().Text+"  →  v"+r.Version.Text;
    Show(T("downloading"),to,"0 %",0,null,P("cancel",Back));var zip=await Task.Run(()=>inst.Download(r,v=>Progress("downloading",v,r.Zip.Size),ct));
    Show(T("unpacking"),to,"0 %",0,null,P("cancel",Back));var files=await Task.Run(()=>inst.Unpack(zip,r.Version,v=>Progress("unpacking",v,0),ct));
    cancel=null;locked=true;Show(T("waiting"),to,"",-1,null);await Task.Run(()=>Program.WaitFor(opt.Wait));
    Show(T("installing"),to+"     "+T("dontClose"),"0 %",0,null);await Task.Run(()=>inst.Install(files,r.Version,v=>Progress("installing",v,0)));
    Show(T("done"),"v"+r.Version.Text,T("opening"),1,null);await Task.Delay(900);locked=false;Program.Reopen(inst,opt,"--ironupdater-done");Close();
   }catch(Exception x){cancel=null;Fail(x);}}

  // ---- Mando (XInput) y teclado: arriba y abajo mueven las novedades; izquierda y derecha, los botones; A acepta; B vuelve
  void Scroll(bool up){scroll.ScrollToVerticalOffset(scroll.VerticalOffset+(up?-60:60));}
  void Move(bool right){var f=Keyboard.FocusedElement as Button;int n=buttons.Children.Count;if(n==0)return;int i=f==null?0:buttons.Children.IndexOf(f)+(right?1:-1);((Button)buttons.Children[Math.Max(0,Math.Min(n-1,i))]).Focus();}
  static void Press(Button b){((System.Windows.Automation.Provider.IInvokeProvider)new System.Windows.Automation.Peers.ButtonAutomationPeer(b)).Invoke();}
  [StructLayout(LayoutKind.Sequential)] struct PadState{public uint Packet;public ushort Buttons;public byte L,R;public short X,Y,X2,Y2;}
  [DllImport("xinput1_4.dll")] static extern uint XInputGetState(uint n,out PadState s);
  void Pad(){ushort now=0;try{for(uint n=0;n<4;n++){PadState s;if(XInputGetState(n,out s)==0){now|=s.Buttons;if(s.Y>18000)now|=1;if(s.Y<-18000)now|=2;}}}catch(DllNotFoundException){return;}
   if(!Window.IsActive){padWas=0xFFFF;return;}int fresh=now&~padWas;padWas=now;if((now&1)!=0)Scroll(true);if((now&2)!=0)Scroll(false);if((fresh&4)!=0)Move(false);if((fresh&8)!=0)Move(true);
   if((fresh&0x1000)!=0){var b=Keyboard.FocusedElement as Button;if(b!=null)Press(b);}else if((fresh&0x2000)!=0)Back();}
 }
}
