using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace PunoLauncher {
 // Recorre la interfaz real: cada fila cambia su ajuste, queda guardado y llega al motor. Tambien con un mando virtual.
 public static class RenderTests {
  static List<string> rows=new List<string>();static void Need(bool ok,string n){if(!ok)throw new Exception("RENDER FAIL: "+n);rows.Add(n);}
  static System.Collections.Specialized.StringDictionary Env(Settings s){var e=new System.Collections.Specialized.StringDictionary();s.Validate();s.EngineEnv(e,"C:\\c");return e;}
  static Dictionary<string,string> Map(Settings s){var e=Env(s);var d=new Dictionary<string,string>();foreach(string k in e.Keys)d[k]=e[k];return d;}
  static string Delta(Dictionary<string,string> a,Dictionary<string,string> b){return String.Join(",",a.Keys.Union(b.Keys).Where(k=>!a.ContainsKey(k)||!b.ContainsKey(k)||a[k]!=b[k]).OrderBy(k=>k));}
  static void Idle(Shell s){s.Window.Dispatcher.Invoke(DispatcherPriority.ApplicationIdle,new Action(delegate{}));}
  static Row Find(Shell s,string id){var r=s.Rows.FirstOrDefault(x=>x.Id==id);if(r==null)throw new Exception("RENDER FAIL: missing row "+id);return r;}
  public static int Run(Shell shell,string root){int code=1;string error=null;
   shell.Window.ShowActivated=true;shell.Window.Loaded+=(o,e)=>shell.Window.Dispatcher.BeginInvoke(DispatcherPriority.ApplicationIdle,new Action(()=>{try{Body(shell,root);code=0;}catch(Exception ex){error=ex.ToString();}
    Json.Write(Path.Combine(root,"render-results.json"),new Tests.Result{Passed=rows.ToArray(),Success=code==0,Error=error});shell.Window.Close();}));
   Application.Current.Run(shell.Window);return code;}
  static void Body(Shell shell,string root){
   var c=shell.Store.Config;shell.State=GameStatus.Ready;
   Need(Delta(Map(new Settings()),Map(c)).Length==0,"defaults_equal_new_settings");
   // Cada control: variable del motor que debe cambiar, y nada mas.
   var expect=new[]{"video quality PS2_IRONGS_SCALE","video outputRes PS2_OUTPUT_RES","video filter PS2_SCALE_FILTER","video sharpness PS2_FSR_SHARPNESS","video format -","video mode PS2_DISPLAY,PS2_OUTPUT_SIZE","video vsync PS2_VSYNC","video backend PS2_IRONGS_API","system volume PS2_VOLUME","system perf PS2_MONITOR,PS2_MONITOR_LANG","about autoUpdate -","controls menuPad -","controls stickDpad PS2_STICK_DPAD","controls rumble PS2_RUMBLE","controls gamepad PS2_INPUT_P1,PS2_INPUT_P2","controls keyboard PS2_INPUT_P1"};
   var upper=new HashSet<string>();
   foreach(var x in expect){var w=x.Split(' ');c.Reset();shell.Open(w[0]);var before=Map(c);var aspect=c.Aspect;var combo=c.MenuPad;var row=Find(shell,w[1]);shell.Change(row,w[1]=="volume"?-1:1);Idle(shell);
    if(w[1]=="mode"){}
    var got=Delta(before,Map(c)).ToUpperInvariant();if(w[1]=="format")Need(c.Aspect!=aspect&&got=="","control_format");else if(w[1]=="autoUpdate")Need(!c.AutoUpdate&&got==""&&!new Store(shell.Store.Root).Config.AutoUpdate,"control_autoUpdate");else if(w[1]=="menuPad")Need(combo=="l3r3"&&c.MenuPad=="selectstart"&&got==""&&new Store(shell.Store.Root).Config.MenuPad==c.MenuPad&&IronMenu.Text(c).Contains("menupad=selectstart\n"),"control_menuPad");else Need(got==w[2],"control_"+w[1]+"="+got);
    Need(Delta(Map(new Store(shell.Store.Root).Config),Map(c))=="","saved_"+w[1]);}
   c.Reset();shell.Open("video");shell.Change(Find(shell,"monitorPick"),1);Need(c.Display==Screens.All()[0].Name&&Env(c)["PS2_DISPLAY"]==c.Display,"control_monitor");
   // Dependencias entre filas.
   c.Reset();shell.Open("video");c.Filter="bilinear";shell.Update();Need(!Find(shell,"outputRes").Active()&&!Find(shell,"sharpness").Active(),"bilinear_greys_resolution_and_sharpness");shell.Change(Find(shell,"outputRes"),1);Need(c.OutputRes=="auto","greyed_row_does_nothing");c.Mode="window";shell.Update();Need(Find(shell,"outputRes").Active(),"resolution_active_in_window");
   foreach(var f in Settings.Filters){c.Filter=f;shell.Update();Need(Find(shell,"sharpness").Active()==(f=="fsr"),"sharpness_only_fsr_"+f);}
   // Cada valor de cada fila se puede alcanzar.
   c.Reset();foreach(var q in new[]{new[]{"quality","3"},new[]{"outputRes","6"},new[]{"filter","3"},new[]{"format","2"},new[]{"mode","2"},new[]{"backend","3"}}){shell.Open("video");var r=Find(shell,q[0]);var seen=new HashSet<string>();for(int i=0;i<8;i++){seen.Add(r.Value());shell.Change(r,1);}Need(seen.Count==int.Parse(q[1]),"values_"+q[0]+"="+String.Join("/",seen));c.Reset();}
   shell.Open("system");for(int i=0;i<25;i++)shell.Change(Find(shell,"volume"),-1);Need(c.Volume==0&&Env(c)["PS2_VOLUME"]=="0","volume_zero");for(int i=0;i<25;i++)shell.Change(Find(shell,"volume"),1);Need(c.Volume==100&&!Env(c).ContainsKey("PS2_VOLUME"),"volume_full");
   // Sin modulos reservados a la vista.
   Need(!shell.Rows.Any(r=>r.Id.Contains("ironmenu")||r.Id.Contains("ironupdater"))&&shell.Newer==null&&Modules.Ready("ironmenu")&&Modules.Ready("ironupdater")&&Modules.Ready("ironcheats"),"reserved_modules_not_shown");
   // Trucos: cada fila escribe solo lo suyo, y las que no pueden actuar quedan atenuadas con su motivo.
   c.Reset();shell.Open("ironcheats");Need(String.Join(",",shell.Rows.Select(r=>r.Id))=="cheatsEnable,cheatLife1,cheatLife2,cheatKo,cheatDamage,cheatCharacters,cheatBowl,cheatVideos","cheat_rows");foreach(var r in shell.Rows.Skip(1)){Need(!r.Active(),"cheat_off_"+r.Id);shell.Change(r,1);}Need(c.CheatsText()==new Settings().CheatsText()&&!c.CheatsActive,"cheats_need_master_switch");
   shell.Change(Find(shell,"cheatsEnable"),1);foreach(var q in new[]{"cheatLife1|p1.infinite_health = 1","cheatLife2|p2.infinite_health = 1","cheatKo|p1.one_hit_ko = 1","cheatDamage|p1.damage = 2","cheatCharacters|game.unlock_characters = 1","cheatBowl|game.unlock_bowl = 1","cheatVideos|game.unlock_videos = 1"}){var w=q.Split('|');var a=c.CheatsText().Split('\n');shell.Change(Find(shell,w[0]),1);var b=c.CheatsText().Split('\n');Need(String.Join(";",b.Except(a))==w[1]&&c.CheatsActive&&new Store(shell.Store.Root).Config.CheatsText()==c.CheatsText(),"cheat_"+w[0]);shell.Change(Find(shell,w[0]),-1);Need(!c.CheatsActive,"cheat_undone_"+w[0]);}
   {var r=Find(shell,"cheatDamage");var seen=new List<string>();for(int i=0;i<5;i++){seen.Add(r.Value());shell.Change(r,1);}Need(String.Join(" ",seen)=="x1 x2 x3 x5 x10"&&c.CheatDamage==1,"cheat_damage_values");shell.Change(r,1);shell.Change(Find(shell,"cheatKo"),1);Need(!r.Active()&&r.Help()==shell.T["cheatVsKo"]&&Find(shell,"cheatKo").Active(),"cheat_ko_greys_damage");shell.Change(r,1);Need(c.CheatDamage==2,"cheat_greyed_damage_fixed");shell.Change(Find(shell,"cheatLife2"),1);Need(!Find(shell,"cheatKo").Active()&&!r.Active()&&Find(shell,"cheatKo").Help()==shell.T["cheatVsLife2"],"cheat_life2_greys_both");}
   // Teclas.
   c.Reset();shell.Open("controls");shell.AskKey(c.Players[0],14);Need(shell.DialogOpen,"key_dialog");Key(shell,System.Windows.Input.Key.F9);Need(shell.DialogOpen&&c.Players[0].Keys[14]==29,"key_f9_refused");Key(shell,System.Windows.Input.Key.X);Need(!shell.DialogOpen&&c.Players[0].Keys[14]==27&&c.Players[0].Keys[13]==29,"key_swap");Need(Env(c)["PS2_INPUT_P1"].Contains("k14=27"),"key_reaches_engine");
   shell.AskKey(c.Players[0],14);Key(shell,System.Windows.Input.Key.Escape);Need(!shell.DialogOpen&&c.Players[0].Keys[14]==27,"key_cancel");shell.AskKey(c.Players[0],4);Key(shell,System.Windows.Input.Key.Up);Need(c.Players[0].Keys[4]==82,"key_arrow");
   // Oferta de actualizacion: novedades desplazables, dos botones, y nada se descarga sin aceptar.
   {var r=Offer();shell.Newer=r;shell.Open("play");Need(shell.Rows[0].Id=="newVersion","update_row_in_play");shell.OfferUpdate(r);Idle(shell);var sv=Shell.Tree<ScrollViewer>((DependencyObject)shell.Window.Content).Last();Need(shell.DialogOpen&&sv.ScrollableHeight>0,"update_notes_scroll");for(int i=0;i<3;i++)shell.Do(Nav.Down);Idle(shell);Need(sv.VerticalOffset>0&&(Keyboard.FocusedElement as Button).Content as string==shell.T["updateNow"],"update_down_moves_notes");shell.Do(Nav.Right);Idle(shell);Need((Keyboard.FocusedElement as Button).Content as string==shell.T["later"],"update_later");shell.Do(Nav.Accept);Idle(shell);Need(!shell.DialogOpen&&!Directory.Exists(Path.Combine(shell.Workspace,".ironupdater")),"update_declined_does_nothing");shell.Newer=null;}
   // Copias de seguridad.
   c.Card=Cards.CreateEmpty(Path.Combine(shell.Store.Root,"Saves","Card-render.ps2"));var made=shell.Service.ManualBackup(c.Card);shell.Open("saves");Need(shell.Rows.Any(r=>r.Id=="backup:"+Path.GetFileName(made)),"backup_listed");
   var old=c.Card;var h=Files.Hash(old);var restored=shell.Service.Restore(made);Need(restored!=old&&c.Card==restored&&File.Exists(old)&&Files.Hash(old)==h&&Files.Hash(restored)==h,"restore_keeps_current");Need(shell.Service.Backups().Count==2,"restore_makes_backup");
   bool refused=false;try{shell.Service.DeleteBackup(old);}catch(InvalidOperationException){refused=true;}Need(refused&&File.Exists(old),"delete_only_backups");shell.Service.DeleteBackup(made);Need(!File.Exists(made)&&!File.Exists(made+".json")&&shell.Service.Backups().Count==1,"delete_backup");
   // Navegacion con teclado por todas las paginas: se llega a todas las filas.
   foreach(var p in Shell.Pages){shell.Open(p);shell.FocusFirst();var seen=new HashSet<string>();for(int i=0;i<60;i++){var f=Keyboard.FocusedElement as Row;if(f!=null)seen.Add(f.Id);shell.Do(Nav.Down);Idle(shell);}Need(shell.Rows.All(r=>seen.Contains(r.Id)),"reach_"+p+"_"+seen.Count+"of"+shell.Rows.Count);shell.Do(Nav.Back);Need(Keyboard.FocusedElement is Button&&(string)((Button)Keyboard.FocusedElement).Tag==p,"back_to_menu_"+p);}
   Need(Directory.GetFiles(shell.Store.Root,"settings-v2.json*").Length<=2,"no_leftover_settings_files");Pad(shell);
   Pictures(shell,root);
  }
  static IronUpdater.Release Offer(){return new IronUpdater.Release{Tag="v0.3.1",Version=IronUpdater.SemVersion.Parse("0.3.1"),Zip=new IronUpdater.Asset{Size=27108439},Body="### English\n\n"+String.Concat(Enumerable.Repeat("- **Example:** a line of release notes that is long enough to wrap in the dialog\n",14))+"\n### Español\n\n"+String.Concat(Enumerable.Repeat("- **Ejemplo:** una línea de novedades lo bastante larga como para partirse en el diálogo\n",14))};}
  static void Key(Shell s,Key k){var m=typeof(Shell).GetMethod("KeyPressed",System.Reflection.BindingFlags.NonPublic|System.Reflection.BindingFlags.Instance);m.Invoke(s,new object[]{k,false});Idle(s);}
  static void Tap(Shell s,int b){s.Pads.TestButton(0,b,true);s.PadTick();Idle(s);s.Pads.TestButton(0,b,false);s.PadTick();Idle(s);}
  static void Pad(Shell s){var c=s.Store.Config;c.Reset();s.StartPads();Need(s.Pads.Available,"sdl_loaded");if(s.Pads.Count==0){Need(s.Pads.TestAttach(),"virtual_pad");s.Pads.Update();}else{rows.Add("SKIPPED_pad_physical_present");return;}
   Need(s.Pads.Count==1,"pad_detected");s.Open("play");s.FocusFirst();
   Tap(s,10);Need(s.PageId=="video","pad_next_section");var r=Keyboard.FocusedElement as Row;Need(r!=null&&r.Id=="quality","pad_focus_first_row");Tap(s,14);Need(c.Quality=="alta","pad_right_changes");Tap(s,13);Need(c.Quality=="equilibrada","pad_left_changes");Tap(s,12);r=Keyboard.FocusedElement as Row;Need(r!=null&&r.Id=="outputRes","pad_down");
   s.Pads.TestAxis(0,1,30000);s.PadTick();Idle(s);s.Pads.TestAxis(0,1,0);s.PadTick();r=Keyboard.FocusedElement as Row;Need(r!=null&&r.Id=="filter","pad_stick");Tap(s,1);Need(!(Keyboard.FocusedElement is Row),"pad_back");
   s.Open("ironcheats");s.FocusFirst();Tap(s,0);Need(c.Cheats,"pad_cheats_on");for(int i=0;i<4;i++)Tap(s,12);r=Keyboard.FocusedElement as Row;Need(r!=null&&r.Id=="cheatDamage","pad_reaches_damage");for(int i=0;i<4;i++)Tap(s,14);Need(c.CheatDamage==10,"pad_damage_x10");Tap(s,11);Tap(s,0);Need(c.CheatKo&&!s.Rows.First(x=>x.Id=="cheatDamage").Active(),"pad_ko");c.Reset();
   s.Open("controls");Need(Find(s,"gamepad").Help()!=s.T["notConnected"],"pad_name_shown");s.AskButton(c.Players[0],14);s.PadTick();s.Pads.TestButton(0,3,true);s.PadTick();Idle(s);Need(!s.DialogOpen&&c.Players[0].Buttons[14]==3&&c.Players[0].Buttons[12]==0,"pad_button_captured_and_swapped");s.Pads.TestButton(0,3,false);s.PadTick();Need(Env(c)["PS2_INPUT_P1"].Contains("p14=3"),"pad_button_reaches_engine");
   s.Message("x","y");Need(s.DialogOpen,"pad_dialog");Tap(s,1);Need(!s.DialogOpen,"pad_closes_dialog");c.Reset();}
  static System.Windows.Interop.HwndSource host;
  static void Pictures(Shell shell,string root){var c=shell.Store.Config;host=new System.Windows.Interop.HwndSource(0,unchecked((int)0x90000000),0,0,0,"capturas",IntPtr.Zero);host.SizeToContent=SizeToContent.WidthAndHeight;var problems=new List<string>();
   foreach(var lang in new[]{"es","en"}){c.Reset();c.Language=lang;shell.T.Load(lang);typeof(Shell).GetMethod("Build",System.Reflection.BindingFlags.NonPublic|System.Reflection.BindingFlags.Instance).Invoke(shell,null);{var el=(FrameworkElement)shell.Window.Content;shell.Window.Content=null;el.Resources=shell.Window.Resources;el.UseLayoutRounding=true;System.Windows.Documents.TextElement.SetFontFamily(el,shell.Window.FontFamily);host.RootVisual=el;}
    foreach(var z in new[]{new[]{820,480},new[]{1280,720},new[]{1280,800},new[]{1920,1080}})foreach(var page in Shell.Pages.Concat(new[]{"noiso","dialog","update","vc"})){
     shell.State=page=="noiso"?GameStatus.Uncompiled:GameStatus.Ready;shell.Open(page=="noiso"?"play":page=="dialog"?"system":page=="update"||page=="vc"?"play":page);shell.FocusFirst();if(page=="vc")shell.NeedRuntime();if(page=="update"){shell.Newer=Offer();shell.Open("play");shell.OfferUpdate(shell.Newer);}if(page=="dialog")shell.Choose(shell.T["defaults"],shell.T["defaultsConfirm"],new Shell.Pick(shell.T["reset"],()=>{}),new Shell.Pick(shell.T["cancel"],null));
     shell.Fit(z[0],z[1]);var cut=Save(shell,Path.Combine(root,lang+"-"+page+"-"+z[0]+"x"+z[1]+".png"),z[0],z[1]);foreach(var t in cut)problems.Add(lang+" "+page+" "+z[0]+": "+t);if(page=="dialog"||page=="update"||page=="vc")shell.CloseDialog();shell.Newer=null;}}
   {c.Reset();c.Cheats=c.CheatKo=c.CheatCharacters=true;c.CheatDamage=3;foreach(var lang in new[]{"es","en"}){shell.T.Load(lang);shell.Open("ironcheats");shell.FocusFirst();shell.Fit(1280,800);foreach(var t in Save(shell,Path.Combine(root,lang+"-trucos-activos.png"),1280,800))problems.Add(t);}}
   Need(problems.Count==0,"no_cut_text "+String.Join(" | ",problems.Distinct().Take(12)));}
  // Texto cortado: un bloque sin ajuste de linea cuyo contenido no cabe en su hueco.
  static List<string> Save(Shell shell,string path,int width,int height){var element=(FrameworkElement)host.RootVisual;
   element.Width=width;element.Height=height;element.UpdateLayout();Idle(shell);if(Math.Abs(element.ActualWidth-width)>1||Math.Abs(element.ActualHeight-height)>1)throw new Exception("RENDER FAIL: size");var focus=Keyboard.FocusedElement as FrameworkElement;if(focus!=null)focus.BringIntoView();Idle(shell);
   var cut=Shell.Tree<TextBlock>(element).Where(t=>t.IsVisible&&t.TextWrapping==TextWrapping.NoWrap&&t.Text!="").Where(t=>{var f=new TextBlock{Text=t.Text,FontSize=t.FontSize,FontFamily=t.FontFamily,FontWeight=t.FontWeight,Padding=t.Padding};f.Measure(new Size(9999,9999));return f.DesiredSize.Width>t.ActualWidth+1.5;}).Select(t=>t.Text).ToList();
   var bmp=new RenderTargetBitmap(width,height,96,96,PixelFormats.Pbgra32);var v=new DrawingVisual();using(var dc=v.RenderOpen())dc.DrawRectangle(new VisualBrush(element){Stretch=Stretch.None,AlignmentX=AlignmentX.Left,AlignmentY=AlignmentY.Top,ViewboxUnits=BrushMappingMode.Absolute,Viewbox=new Rect(0,0,width,height)},null,new Rect(0,0,width,height));bmp.Render(v);
   var png=new PngBitmapEncoder();png.Frames.Add(BitmapFrame.Create(bmp));using(var f=File.Create(path))png.Save(f);element.Width=element.Height=Double.NaN;return cut;}
 }
}
