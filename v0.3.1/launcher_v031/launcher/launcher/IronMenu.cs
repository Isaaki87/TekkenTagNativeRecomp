using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace PunoLauncher {
 // ACABADO F3: los ajustes viajan al menu del juego y vuelven en un archivo de texto (clave=valor). El menu solo propone: aqui se
 // comprueba cada valor, y lo que no sea valido se ignora sin tocar el ajuste que habia.
 public static class IronMenu {
  public const int Restart=40,BackToLauncher=41;
  public static readonly string[] PadCombos={"l3r3","selectstart","off"};
  public static string PathOf(Store s){return Path.Combine(s.Root,"ironmenu.txt");}
  static string B(bool v){return v?"1":"0";}
  public static string Text(Settings c){var s=new StringBuilder();Action<string,string> put=(k,v)=>s.Append(k).Append('=').Append(v).Append('\n');
   put("lang",c.Language=="es"?"es":"en");put("relaunch","1");put("volume",c.Volume.ToString());put("monitor",c.Monitor);put("filter",c.Filter);put("sharpness",c.Sharpness.ToString());put("mode",c.Mode);put("vsync",B(c.VSync));put("quality",c.Quality);put("backend",c.Backend);
   put("p1",c.Players[0].Text());put("p2",c.Players[1].Text());put("stick",B(c.StickDpad));put("rumble",B(c.Rumble));put("menupad",c.MenuPad);
   put("cheats",B(c.Cheats));put("life1",B(c.CheatLifeP1));put("life2",B(c.CheatLifeP2));put("ko",B(c.CheatKo));put("damage",c.CheatDamage.ToString());put("characters",B(c.CheatCharacters));put("bowl",B(c.CheatBowl));put("videos",B(c.CheatVideos));return s.ToString();}
  public static void Write(Store s){File.WriteAllText(PathOf(s),Text(s.Config),new UTF8Encoding(false));}
  public static PlayerInput Player(string text,PlayerInput old){var p=new PlayerInput{Keyboard=old.Keyboard,Pad=old.Pad,Keys=(int[])old.Keys.Clone(),Buttons=(int[])old.Buttons.Clone()};
   foreach(var part in text.Split(';')){var m=Regex.Match(part,@"^(kb|pad|k|p)(\d{0,2})=(-?\d{1,3})$");if(!m.Success)return old;int v=int.Parse(m.Groups[3].Value);var k=m.Groups[1].Value;var bit=m.Groups[2].Value;
    if(k=="kb"&&bit=="")p.Keyboard=v==1;else if(k=="pad"&&bit=="")p.Pad=v;else{int i;if(!int.TryParse(bit,out i)||i>15)return old;if(k=="k")p.Keys[i]=v;else if(k=="p")p.Buttons[i]=v;else return old;}}
   return p.Valid()?p:old;}
  public static void Apply(Settings c,IDictionary<string,string> d){
   Action<string,string[],Action<string>> pick=(k,all,set)=>{string v;if(d.TryGetValue(k,out v)&&all.Contains(v))set(v);};
   Action<string,Action<bool>> flag=(k,set)=>pick(k,new[]{"0","1"},v=>set(v=="1"));
   Action<string,Action<int>> level=(k,set)=>{string v;int n;if(d.TryGetValue(k,out v)&&int.TryParse(v,out n)&&n>=0&&n<=100)set(n);};
   level("volume",v=>c.Volume=v);level("sharpness",v=>c.Sharpness=v);pick("monitor",Settings.Monitors,v=>c.Monitor=v);pick("filter",Settings.Filters,v=>c.Filter=v);pick("mode",new[]{"borderless","window"},v=>c.Mode=v);flag("vsync",v=>c.VSync=v);
   pick("quality",Settings.Qualities,v=>c.Quality=v);pick("backend",Settings.Backends,v=>c.Backend=v);string p;if(d.TryGetValue("p1",out p))c.Players[0]=Player(p,c.Players[0]);if(d.TryGetValue("p2",out p))c.Players[1]=Player(p,c.Players[1]);
   flag("stick",v=>c.StickDpad=v);flag("rumble",v=>c.Rumble=v);pick("menupad",PadCombos,v=>c.MenuPad=v);
   flag("cheats",v=>c.Cheats=v);flag("life1",v=>c.CheatLifeP1=v);flag("life2",v=>c.CheatLifeP2=v);flag("ko",v=>c.CheatKo=v);pick("damage",Settings.Damages,v=>c.CheatDamage=int.Parse(v));flag("characters",v=>c.CheatCharacters=v);flag("bowl",v=>c.CheatBowl=v);flag("videos",v=>c.CheatVideos=v);}
  // Devuelve true si la ultima partida cambio algo. El archivo se retira una vez leido.
  public static bool Import(Store s){var f=PathOf(s);try{if(s.ConfigBlocked||!File.Exists(f)||new FileInfo(f).Length>16384)return false;var d=new Dictionary<string,string>(StringComparer.Ordinal);
    foreach(var l in File.ReadAllLines(f,Encoding.UTF8)){int i=l.IndexOf('=');if(i>0)d[l.Substring(0,i)]=l.Substring(i+1);}
    string x;if(!d.TryGetValue("changed",out x)||x!="1")return false;Apply(s.Config,d);s.Save();File.Delete(f);s.Event("ironmenu","settings_imported");return true;}catch(IOException){return false;}catch(UnauthorizedAccessException){return false;}}
  // El juego vuelve a abrir este launcher con --ironmenu-restart o --ironmenu-return y su numero de proceso; se espera a que termine.
  public static int Mode(string[] args){for(int i=0;i+1<args.Length;i++){int code=args[i]=="--ironmenu-restart"?Restart:args[i]=="--ironmenu-return"?BackToLauncher:0;int pid;if(code==0||!int.TryParse(args[i+1],out pid))continue;
    try{using(var p=Process.GetProcessById(pid))if(p.ProcessName.StartsWith("TekkenTag",StringComparison.OrdinalIgnoreCase))p.WaitForExit(20000);}catch(ArgumentException){}catch(InvalidOperationException){}return code;}return 0;}
  public static string Command(string workspace,string root){return Service.Quote(System.Reflection.Assembly.GetExecutingAssembly().Location)+" --data-root "+Service.Quote(root)+" --workspace "+Service.Quote(workspace);}
 }
}
