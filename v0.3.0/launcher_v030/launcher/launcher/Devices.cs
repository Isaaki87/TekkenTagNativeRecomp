using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Runtime.Serialization;

namespace PunoLauncher {
 // ---- Pantallas. El nombre de Windows (\\.\DISPLAYn) es el que busca el motor; si ya no existe, usa la principal.
 public sealed class ScreenInfo { public string Name;public int Width,Height,WorkHeight;public bool Primary; }
 public static class Screens {
  public static List<ScreenInfo> All(){return System.Windows.Forms.Screen.AllScreens.OrderByDescending(s=>s.Primary).Select(s=>new ScreenInfo{Name=s.DeviceName.TrimEnd('\0'),Width=s.Bounds.Width,Height=s.Bounds.Height,WorkHeight=s.WorkingArea.Height,Primary=s.Primary}).ToList();}
  public static ScreenInfo Find(string name){var all=All();return all.FirstOrDefault(s=>s.Name==name)??all.First();}
 }

 // ---- Teclas y botones de cada jugador. Las teclas se guardan como posicion fisica (codigo SDL), que es lo que lee el motor.
 [DataContract] public class PlayerInput {
  [DataMember] public bool Keyboard;
  [DataMember] public int Pad;              // 0 ninguno, 1 primer mando, 2 segundo
  [DataMember] public int[] Keys,Buttons;   // por boton de PS2 (bit del mando original)
  public const int TriggerLeft=100,TriggerRight=101;
  public static readonly int[] Shown={4,6,7,5,15,12,14,13,10,11,8,9,3,0};   // orden en pantalla
  public static readonly string[] Symbols={"SELECT","L3","R3","START","▲","▶","▼","◀","L2","R2","L1","R1","△","○","✕","□"};
  static readonly int[] Keys1={42,0,0,40,82,79,81,80,30,31,20,26,22,27,29,4},Keys2={37,0,0,38,12,15,14,13,34,35,21,24,28,11,10,23};
  static readonly int[] Pads={4,7,8,6,11,14,12,13,TriggerLeft,TriggerRight,9,10,3,1,0,2};
  public static PlayerInput Default(int player){return new PlayerInput{Keyboard=player==0,Pad=player+1,Keys=(int[])(player==0?Keys1:Keys2).Clone(),Buttons=(int[])Pads.Clone()};}
  public bool Valid(){return Pad>=0&&Pad<=2&&Keys!=null&&Keys.Length==16&&Buttons!=null&&Buttons.Length==16&&Keys.All(k=>k==0||KeyNames.Known(k))&&Buttons.All(b=>b>=-1&&b<=20||b==TriggerLeft||b==TriggerRight);}
  // El teclado de J2 no interviene mientras este apagado: sigue siendo la configuracion de siempre.
  public bool IsDefault(int player){var d=Default(player);return Keyboard==d.Keyboard&&Pad==d.Pad&&Buttons.SequenceEqual(d.Buttons)&&(!Keyboard||Keys.SequenceEqual(d.Keys));}
  public string Text(){var s=new StringBuilder("kb="+(Keyboard?1:0)+";pad="+Pad);for(int i=0;i<16;i++)s.Append(";k"+i+"="+Keys[i]+";p"+i+"="+Buttons[i]);return s.ToString();}
  // Cada tecla o boton sirve para una sola accion del jugador: si ya estaba en uso, las dos acciones se intercambian.
  public void SetKey(int bit,int key){Swap(Keys,bit,key);}
  public void SetButton(int bit,int button){Swap(Buttons,bit,button);}
  static void Swap(int[] a,int bit,int value){int other=Array.IndexOf(a,value);if(other>=0&&other!=bit)a[other]=a[bit];a[bit]=value;}
 }
 public static class KeyNames {
  // codigo SDL -> codigo de exploracion de Windows (0x1xx = extendida)
  static readonly Dictionary<int,int> scan=new Dictionary<int,int>();
  static KeyNames(){
   var letters=new[]{0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C};for(int i=0;i<26;i++)scan[4+i]=letters[i];
   for(int i=0;i<10;i++)scan[30+i]=2+i;
   var rest=new[]{40,0x1C,42,0x0E,43,0x0F,44,0x39,45,0x0C,46,0x0D,47,0x1A,48,0x1B,49,0x2B,51,0x27,52,0x28,53,0x29,54,0x33,55,0x34,56,0x35,57,0x3A,73,0x152,74,0x147,75,0x149,76,0x153,77,0x14F,78,0x151,79,0x14D,80,0x14B,81,0x150,82,0x148,84,0x135,85,0x37,86,0x4A,87,0x4E,88,0x11C,89,0x4F,90,0x50,91,0x51,92,0x4B,93,0x4C,94,0x4D,95,0x47,96,0x48,97,0x49,98,0x52,99,0x53,100,0x56,224,0x1D,225,0x2A,228,0x11D,229,0x36};
   for(int i=0;i<rest.Length;i+=2)scan[rest[i]]=rest[i+1];
  }
  [DllImport("user32.dll")]static extern uint MapVirtualKey(uint code,uint type);
  [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetKeyNameText(int lParam,StringBuilder text,int size);
  public static bool Known(int key){return scan.ContainsKey(key);}
  public static int FromKey(System.Windows.Input.Key key){uint v=MapVirtualKey((uint)System.Windows.Input.KeyInterop.VirtualKeyFromKey(key),4);int s=(int)(v&0xFF)|((v&0xFF00)!=0?0x100:0);
   if(new[]{System.Windows.Input.Key.Left,System.Windows.Input.Key.Right,System.Windows.Input.Key.Up,System.Windows.Input.Key.Down,System.Windows.Input.Key.Insert,System.Windows.Input.Key.Delete,System.Windows.Input.Key.Home,System.Windows.Input.Key.End,System.Windows.Input.Key.PageUp,System.Windows.Input.Key.PageDown}.Contains(key))s|=0x100;
   foreach(var p in scan)if(p.Value==s)return p.Key;return 0;}
  public static string Name(int key){int s;if(!scan.TryGetValue(key,out s))return "—";switch(key){case 79:return "→";case 80:return "←";case 81:return "↓";case 82:return "↑";}var b=new StringBuilder(64);return GetKeyNameText((s&0xFF)<<16|((s&0x100)!=0?1<<24:0),b,64)>0?b.ToString():"#"+key;}
 }
 public static class ButtonNames {
  static readonly string[] names={"A","B","X","Y","View","Guide","Menu","LS","RS","LB","RB","▲","▼","◀","▶","Share","P1","P2","P3","P4","Pad"};
  public static string Name(int b){return b==PlayerInput.TriggerLeft?"LT":b==PlayerInput.TriggerRight?"RT":b>=0&&b<names.Length?names[b]:"—";}
 }

 // ---- Mandos con la misma biblioteca, el mismo orden y los mismos botones que el juego (SDL2.dll del paquete).
 public sealed class Pads : IDisposable {
  const string D="SDL2.dll";
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]static extern IntPtr LoadLibrary(string path);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern void SDL_SetMainReady();
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_SetHint([MarshalAs(UnmanagedType.LPStr)]string n,[MarshalAs(UnmanagedType.LPStr)]string v);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_Init(uint f);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern void SDL_Quit();
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern void SDL_GameControllerUpdate();
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_NumJoysticks();
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_IsGameController(int i);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_JoystickGetDeviceInstanceID(int i);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern IntPtr SDL_GameControllerOpen(int i);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern void SDL_GameControllerClose(IntPtr c);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_GameControllerGetAttached(IntPtr c);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern byte SDL_GameControllerGetButton(IntPtr c,int b);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern short SDL_GameControllerGetAxis(IntPtr c,int a);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern IntPtr SDL_GameControllerName(IntPtr c);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_GameControllerRumble(IntPtr c,ushort lo,ushort hi,uint ms);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_JoystickAttachVirtual(int type,int axes,int buttons,int hats);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern IntPtr SDL_GameControllerGetJoystick(IntPtr c);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_JoystickSetVirtualButton(IntPtr j,int b,byte v);
  [DllImport(D,CallingConvention=CallingConvention.Cdecl)]static extern int SDL_JoystickSetVirtualAxis(IntPtr j,int a,short v);
  sealed class Pad{public IntPtr Handle;public int Id;}
  readonly Pad[] slots=new Pad[2];bool ready;
  public Pads(string bin){try{
    if(LoadLibrary(Path.Combine(bin,D))==IntPtr.Zero)return;
    SDL_SetMainReady();SDL_SetHint("SDL_JOYSTICK_THREAD","1");SDL_SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS","1");SDL_SetHint("SDL_NO_SIGNAL_HANDLERS","1");ready=SDL_Init(0x2000)==0;
   }catch(DllNotFoundException){}catch(EntryPointNotFoundException){}}
  public bool Available{get{return ready;}}
  // Mismo reparto que el motor: cada mando nuevo ocupa el primer hueco libre.
  public void Update(){if(!ready)return;SDL_GameControllerUpdate();
   for(int s=0;s<2;s++)if(slots[s]!=null&&SDL_GameControllerGetAttached(slots[s].Handle)==0){SDL_GameControllerClose(slots[s].Handle);slots[s]=null;}
   for(int i=0;i<SDL_NumJoysticks();i++){if(SDL_IsGameController(i)==0)continue;int id=SDL_JoystickGetDeviceInstanceID(i);if(slots.Any(p=>p!=null&&p.Id==id))continue;int free=Array.IndexOf(slots,null);if(free<0)break;var h=SDL_GameControllerOpen(i);if(h!=IntPtr.Zero)slots[free]=new Pad{Handle=h,Id=id};}}
  public string Name(int slot){var p=slots[slot];if(p==null)return null;var s=Marshal.PtrToStringAnsi(SDL_GameControllerName(p.Handle));return String.IsNullOrEmpty(s)?"Mando":s;}
  public int Count{get{return slots.Count(p=>p!=null);}}
  public bool Down(int slot,int button){var p=slots[slot];if(p==null)return false;if(button==PlayerInput.TriggerLeft)return SDL_GameControllerGetAxis(p.Handle,4)>12000;if(button==PlayerInput.TriggerRight)return SDL_GameControllerGetAxis(p.Handle,5)>12000;return SDL_GameControllerGetButton(p.Handle,button)!=0;}
  public int Pressed(int slot){for(int b=0;b<21;b++)if(b!=5&&Down(slot,b))return b;return Down(slot,PlayerInput.TriggerLeft)?PlayerInput.TriggerLeft:Down(slot,PlayerInput.TriggerRight)?PlayerInput.TriggerRight:-1;}
  public int StickX(int slot){return slots[slot]==null?0:SDL_GameControllerGetAxis(slots[slot].Handle,0);}
  public int StickY(int slot){return slots[slot]==null?0:SDL_GameControllerGetAxis(slots[slot].Handle,1);}
  public void Buzz(){foreach(var p in slots)if(p!=null)SDL_GameControllerRumble(p.Handle,0xA000,0xA000,250);}
  // solo pruebas: mando virtual de SDL
  public bool TestAttach(){return ready&&SDL_JoystickAttachVirtual(1,6,21,0)>=0;}
  public void TestButton(int slot,int b,bool down){SDL_JoystickSetVirtualButton(SDL_GameControllerGetJoystick(slots[slot].Handle),b,(byte)(down?1:0));}
  public void TestAxis(int slot,int a,short v){SDL_JoystickSetVirtualAxis(SDL_GameControllerGetJoystick(slots[slot].Handle),a,v);}
  public void Dispose(){if(!ready)return;ready=false;for(int s=0;s<2;s++)if(slots[s]!=null){SDL_GameControllerClose(slots[s].Handle);slots[s]=null;}SDL_Quit();}
 }

 // ---- Buscar la ISO: por tamano exacto y por la identificacion del disco. La firma completa se comprueba al prepararla.
 public static class IsoFinder {
  static readonly string[] skip={"windows","program files","program files (x86)","programdata","$recycle.bin","system volume information","appdata","node_modules",".git","recovery","perflogs"};
  public static List<string> Places(string workspace,string known){
   var r=new List<string>();Action<string> add=p=>{try{if(!String.IsNullOrEmpty(p)&&Directory.Exists(p)&&!r.Contains(p,StringComparer.OrdinalIgnoreCase))r.Add(p);}catch{}};
   if(!String.IsNullOrEmpty(known))try{add(Path.GetDirectoryName(known));}catch{}
   add(workspace);var user=Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);add(Path.Combine(user,"Downloads"));add(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory));add(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments));
   foreach(var d in DriveInfo.GetDrives())try{if(d.IsReady&&(d.DriveType==DriveType.Fixed||d.DriveType==DriveType.Removable))add(d.RootDirectory.FullName);}catch{}
   return r;}
  public static bool Matches(string file){try{if(new FileInfo(file).Length!=Catalog.IsoBytes)return false;using(var d=new Disc(file))return d.Serial=="SLUS-20001"&&d.Version=="2.00";}catch{return false;}}
  public static List<string> Find(IEnumerable<string> places,int depth,TimeSpan limit,CancellationToken ct){
   var found=new List<string>();var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);var clock=System.Diagnostics.Stopwatch.StartNew();
   var queue=new Queue<KeyValuePair<string,int>>(places.Select(p=>new KeyValuePair<string,int>(p,0)));   // por niveles: lo mas a mano primero
   while(queue.Count>0&&clock.Elapsed<limit){ct.ThrowIfCancellationRequested();var at=queue.Dequeue();if(!seen.Add(at.Key.TrimEnd('\\')))continue;
    try{foreach(var f in Directory.EnumerateFiles(at.Key,"*.iso"))if(!found.Contains(f,StringComparer.OrdinalIgnoreCase)&&Matches(f))found.Add(f);
     if(at.Value<depth)foreach(var d in new DirectoryInfo(at.Key).EnumerateDirectories())if((d.Attributes&(FileAttributes.ReparsePoint|FileAttributes.System))==0&&!skip.Contains(d.Name.ToLowerInvariant()))queue.Enqueue(new KeyValuePair<string,int>(d.FullName,at.Value+1));
    }catch(UnauthorizedAccessException){}catch(IOException){}}
   return found;}
 }
}
