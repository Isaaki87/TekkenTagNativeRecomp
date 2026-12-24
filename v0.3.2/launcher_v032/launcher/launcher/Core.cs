using System;
using System.IO;
using System.Linq;
using System.Text;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using System.IO.Compression;

[assembly: System.Reflection.AssemblyTitle("Tekken Tag Tournament — Native Recomp Launcher")]
[assembly: System.Reflection.AssemblyVersion("0.3.2.0")]
[assembly: System.Reflection.AssemblyProduct("Tekken Tag Tournament Native Recomp")]
[assembly: System.Reflection.AssemblyInformationalVersion("0.3.2")]
[assembly: System.Reflection.AssemblyCompany("Native Recomp project")]
[assembly: System.Reflection.AssemblyFileVersion("0.3.2.0")]
namespace PunoLauncher {
 // v0.2.2: processors without AVX2 use bin\TekkenTag-sse41.exe (same sources built for x86-64; VU0 SSE4.1 paths). Chosen automatically.
 public static class Cpu {
  [DllImport("kernel32.dll")] static extern bool IsProcessorFeaturePresent(uint feature);
  public static bool? Force;  // tests only
  public static bool Avx2 {get{if(Force.HasValue)return Force.Value;try{return IsProcessorFeaturePresent(40);}catch{return false;}}}  // PF_AVX2_INSTRUCTIONS_AVAILABLE
  public static string EngineExe {get{return Avx2?"TekkenTag.exe":"TekkenTag-sse41.exe";}}
 }
 // F3: ajustes simplificados. Lo interno (IronGS, agrupamiento de primitivas, espera de VU1, arquitectura, escalado) no se guarda: es fijo o automatico.
 [DataContract] public class Settings {
  [DataMember] public int Schema=2;
  [DataMember] public string Install="",InstallName="Installation",Engine="f61e",EngineDirectory="",Card="",Background="",Language="";
  [DataMember] public string Aspect="4:3",Quality="equilibrada",Backend="d3d12",OutputRes="auto",Mode="borderless";
  [DataMember] public bool StickDpad,Cheats,CheatLifeP1,CheatLifeP2,CheatKo,CheatCharacters,CheatBowl,CheatVideos;
  [DataMember] public int CheatDamage;  // ACABADO F2: x1, x2, x3, x5 o x10; x1 es el juego original
  // ACABADO F1. Un settings-v2 de EUROPA F3/F4 no trae estos campos: se rellenan con estos valores y el motor recibe lo mismo que antes.
  [DataMember] public string Filter,Display,Monitor,MenuPad;
  [DataMember] public int Sharpness,Volume;
  [DataMember] public bool VSync,Rumble,AutoUpdate;
  [DataMember] public PlayerInput[] Players;
  void NewDefaults(){Filter="fsr";MenuPad="l3r3";Display="";Monitor="off";Sharpness=0;Volume=100;VSync=Rumble=true;AutoUpdate=true;CheatDamage=1;Players=new[]{PlayerInput.Default(0),PlayerInput.Default(1)};}
  public Settings(){NewDefaults();}
  [OnDeserializing] void BeforeRead(StreamingContext c){NewDefaults();}
  public static readonly string[] Filters={"bilinear","lanczos","fsr"},Monitors={"off","basic","advanced"};
  // Con el filtro bilineal a pantalla completa la imagen va directa a la pantalla: ahi la resolucion no interviene, pero se envia igual por si el filtro se cambia desde IronMenu.
  public bool OutputResApplies{get{return Mode=="window"||Filter!="bilinear";}}
  public static readonly string[] Qualities={"ahorro","equilibrada","alta"},Scales={"1","1.5","2"},Backends={"d3d11","d3d12","vulkan"},OutputResolutions={"auto","720","900","1080","1440","2160"};
  public string Scale{get{return Scales[Math.Max(0,Array.IndexOf(Qualities,Quality))];}}
  public string EngineExe{get{return Cpu.EngineExe;}}
  // Prioridades: la vida infinita del jugador 2 anula el dano del jugador 1, y el KO de un golpe manda sobre el multiplicador.
  // Aqui solo sale lo que de verdad actua; el motor aplica las mismas reglas por su cuenta.
  public static readonly string[] Damages={"1","2","3","5","10"};
  public bool KoApplies{get{return !CheatLifeP2;}}
  public bool DamageApplies{get{return !CheatLifeP2&&!CheatKo;}}
  bool KoOn{get{return CheatKo&&KoApplies;}}
  int DamageOn{get{return DamageApplies?CheatDamage:1;}}
  public bool CheatsActive{get{return Cheats&&(CheatLifeP1||CheatLifeP2||KoOn||DamageOn>1||CheatCharacters||CheatBowl||CheatVideos);}}
  public string CheatsText(){return "enabled = 1\np1.infinite_health = "+(CheatLifeP1?1:0)+"\np2.infinite_health = "+(CheatLifeP2?1:0)+"\np1.one_hit_ko = "+(KoOn?1:0)+"\np1.damage = "+DamageOn+"\ngame.unlock_characters = "+(CheatCharacters?1:0)+"\ngame.unlock_bowl = "+(CheatBowl?1:0)+"\ngame.unlock_videos = "+(CheatVideos?1:0)+"\n";}
  public void EngineEnv(System.Collections.Specialized.StringDictionary env,string cache){
   env["PS2_GS"]="irongs";env["PS2_IRONGS_API"]=Backend;env["PS2_IRONGS_SCALE"]=Scale;env["PS2_SCALE_FILTER"]=Filter;if(Backend!="d3d11")env["PS2_IRONGS_SHADERS"]="general";env["PS2_DPI_AWARE"]="1";env["PS2_IRONGS_CACHE"]=cache;
   if(Filter=="fsr"&&Sharpness>0)env["PS2_FSR_SHARPNESS"]=(2.0*(100-Sharpness)/100).ToString("0.00",System.Globalization.CultureInfo.InvariantCulture);
   if(OutputRes!="auto")env["PS2_OUTPUT_RES"]=OutputRes;
   var screen=Screens.Find(Display);if(Mode=="window"){env["PS2_DISPLAY"]=screen.Name;env["PS2_OUTPUT_SIZE"]=WindowSize(screen.WorkHeight);}else if(Display!="")env["PS2_DISPLAY"]=Display;
   if(!VSync)env["PS2_VSYNC"]="0";if(Volume<100)env["PS2_VOLUME"]=Volume.ToString();if(!Rumble)env["PS2_RUMBLE"]="0";if(StickDpad)env["PS2_STICK_DPAD"]="1";
   if(Monitor!="off"){env["PS2_MONITOR"]=Monitor=="basic"?"basico":"avanzado";env["PS2_MONITOR_LANG"]=Language=="es"?"es":"en";}
   for(int n=0;n<2;n++)if(!Players[n].IsDefault(n))env["PS2_INPUT_P"+(n+1)]=Players[n].Text();}
  public string WindowSize(int workHeight){int rows=OutputRes=="auto"?Math.Max(480,workHeight*3/4):int.Parse(OutputRes);return (Aspect=="16:9"?(rows*16+8)/9:(rows*4+2)/3)+"x"+rows;}
  public void Validate(){if(Schema!=2)throw new InvalidDataException("Versión de configuración no compatible; se conserva el archivo original.");if(!Regex.IsMatch(InstallName??"",@"^Installation(?:-[a-f0-9]{8})?$"))InstallName="Installation";if(!Qualities.Contains(Quality))Quality="equilibrada";if(!Backends.Contains(Backend))Backend="d3d12";if(!OutputResolutions.Contains(OutputRes))OutputRes="auto";if(Aspect!="4:3"&&Aspect!="16:9")Aspect="4:3";if(Mode!="window"&&Mode!="borderless")Mode="borderless";if(!Filters.Contains(Filter))Filter="fsr";if(!Monitors.Contains(Monitor))Monitor="off";if(!IronMenu.PadCombos.Contains(MenuPad))MenuPad="l3r3";Sharpness=Math.Max(0,Math.Min(100,Sharpness));Volume=Math.Max(0,Math.Min(100,Volume));if(!Damages.Contains(CheatDamage.ToString()))CheatDamage=1;if(!Regex.IsMatch(Display??"",@"^(\\\\\.\\DISPLAY\d{1,3})?$"))Display="";Display=Display??"";if(Players==null||Players.Length!=2)Players=new[]{PlayerInput.Default(0),PlayerInput.Default(1)};for(int n=0;n<2;n++)if(Players[n]==null||!Players[n].Valid())Players[n]=PlayerInput.Default(n);if(Players[0].Pad!=0&&Players[0].Pad==Players[1].Pad)Players[1].Pad=0;if(!Catalog.Engines.Any(e=>e.Id==Engine)){Engine="f61e";Aspect="4:3";}}
  public void Reset(){var d=new Settings();Aspect=d.Aspect;Quality=d.Quality;Backend=d.Backend;OutputRes=d.OutputRes;Mode=d.Mode;StickDpad=Cheats=CheatLifeP1=CheatLifeP2=CheatKo=CheatCharacters=CheatBowl=CheatVideos=false;NewDefaults();}
 }
 // Ajustes de v0.1.0 a v0.2.3-f5.4 (settings-v1.json). Solo se leen: el archivo antiguo no se modifica nunca.
 [DataContract] public class SettingsV1 {
  [DataMember] public int Schema,Scale;
  [DataMember] public string Install,InstallName,Card,Language,Aspect,Mode,Backend,OutputRes,ScaleMode,Renderer,IronScale;
  [DataMember] public bool StickDpad;
  public static string NearestQuality(SettingsV1 o){
   if(o.Renderer=="irongs")return o.IronScale=="2"?"alta":(o.IronScale=="1.5"||o.IronScale=="1.75"?"equilibrada":"ahorro");
   var m=String.IsNullOrEmpty(o.ScaleMode)?(o.Scale<1?1:o.Scale).ToString():o.ScaleMode;return m=="1"?"ahorro":(m=="2x1"||m=="1x2"?"equilibrada":"alta");}
  public Settings Migrate(){if(Schema!=1)throw new InvalidDataException("schema");var s=new Settings{Install=Install??"",InstallName=InstallName,Card=Card??"",Language=Language??"",Aspect=Aspect,Mode=Mode,Backend=Backend,OutputRes=OutputRes,StickDpad=StickDpad,Quality=NearestQuality(this)};s.Validate();return s;}
 }
 [DataContract] public class EngineInfo {
  [DataMember] public string Id,Name,Hint,Notes;
  [DataMember] public bool Experimental,Horplus;
  [DataMember] public Dictionary<string,string> Files;   // distributed files
  [DataMember] public Dictionary<string,string> Built;   // engines completed on this computer
  public override string ToString(){return Name+(Experimental?" · experimental":" · referencia");}
 }
 public static class Catalog {
  public const string IsoHash="b6b7286de3f23f67659f25c42a681a0681ee988b35bbd139356f8ac0d9398956", ElfHash="8057ac6ffcdbe86f1956804797be85fca808811bf9ceb5e9e8dac1e4b05f889a";
  public const string CardHash="262618984df7f3e8a9e61eff204ac40c242d421c503eb1e13371679e494a45cd";
  public const long IsoBytes=634030080,CardBytes=8650752;
  public static EngineInfo[] Engines=Json.Resource<EngineInfo[]>("engines.json");
  public static EngineInfo Get(string id){var e=Engines.FirstOrDefault(x=>x.Id==id);if(e==null)throw new InvalidDataException("Motor no reconocido.");return e;}
 }
 public static class Json {
  public static T Read<T>(string p){using(var f=File.OpenRead(p))return (T)new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).ReadObject(f);}
  public static T Resource<T>(string name){using(var s=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream(name)){if(s==null)throw new FileNotFoundException("Falta recurso del launcher.");return (T)new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).ReadObject(s);}}
  public static void Write<T>(string p,T obj){Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(p)));var tmp=p+"."+Guid.NewGuid().ToString("N")+".tmp";using(var f=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).WriteObject(f,obj);f.Flush(true);}
   for(int n=0;;n++)try{if(File.Exists(p))File.Replace(tmp,p,p+".previous");else File.Move(tmp,p);return;}catch(IOException){if(n==10||!File.Exists(tmp))throw;Thread.Sleep(50);}}   // un antivirus o un indexador puede tener el archivo abierto un instante
 }
 public class Store {
  public readonly string Root;public Settings Config;public bool ConfigBlocked;
  public Store(string root){Root=Path.GetFullPath(root);Directory.CreateDirectory(Root);Directory.CreateDirectory(Path.Combine(Root,"Logs"));var p=Path.Combine(Root,"settings-v2.json");var old=Path.Combine(Root,"settings-v1.json");try{if(File.Exists(p))Config=Json.Read<Settings>(p);else if(File.Exists(old)){try{Config=Json.Read<SettingsV1>(old).Migrate();Event("config","migrated_v1");}catch{Config=new Settings();Event("config","v1_unreadable_preserved");}}else Config=new Settings();Config.Validate();}catch{Config=new Settings();ConfigBlocked=true;Event("config","unreadable_preserved");}Event("startup","launcher_1_0");}
  static bool SafeEvent(string code){return new[]{"launcher_1_0","background_loaded","background_not_supplied","background_unreadable","saved","migrated_v1","v1_unreadable_preserved","unreadable_preserved","compatible_sha256","started","resources_ready","canceled_preserved","created_blank_format_in_game","backup_created","backup_deleted","old_automatic_backups_pruned","restored_to_new_card"}.Contains(code)||Catalog.Engines.Any(e=>code=="started_"+e.Id)||Regex.IsMatch(code,@"^exit_-?\d+$")||Regex.IsMatch(code,@"^[A-Za-z]{1,60}Exception$");}
  public void Save(){if(ConfigBlocked)throw new InvalidOperationException("Configuración anterior no compatible. Elija otro directorio de datos o restaure una copia; no se sobrescribe.");Config.Validate();Json.Write(Path.Combine(Root,"settings-v2.json"),Config);Event("config","saved");}
  public void Event(string group,string code){lock(this){File.AppendAllText(Path.Combine(Root,"Logs",group+".log"),DateTime.UtcNow.ToString("o")+" "+Regex.Replace(code,"[^a-zA-Z0-9_.:-]","_")+Environment.NewLine,Encoding.UTF8);}}
  // v0.3.1: lo que el motor escribe de cada sesion (configuracion en uso, un resumen por segundo, cambios de ventana y resumen final). Sin rutas ni nombres.
  static readonly string[] MetricPrefixes={"[present-callback]","[ee] stopped","[sesion]","[s] ","[ventana] ","[sesion-fin]","[irongs] ERROR"};
  public static bool MetricLine(string x){return MetricPrefixes.Any(m=>x.StartsWith(m,StringComparison.Ordinal))&&!Regex.IsMatch(x,@"[A-Za-z]:[\\/]");}
  static string EngineHash(){try{var p=Path.Combine(Path.GetDirectoryName(typeof(Store).Assembly.Location),"bin",Cpu.EngineExe);return File.Exists(p)?Files.Hash(p):"no disponible";}catch{return "no disponible";}}
  public string Export(){var dst=Path.Combine(Root,"diagnostico-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,6)+".zip");using(var f=new FileStream(dst,FileMode.CreateNew))using(var zip=new ZipArchive(f,ZipArchiveMode.Create)){foreach(var log in Directory.GetFiles(Path.Combine(Root,"Logs"),"*.log").Where(x=>new[]{"startup","config","iso","preparation","errors","execution","memory"}.Contains(Path.GetFileNameWithoutExtension(x)))){var e=zip.CreateEntry("logs/"+Path.GetFileName(log));using(var w=new StreamWriter(e.Open()))foreach(var line in File.ReadLines(log)){var at=line.IndexOf(' ');var code=at>=0?line.Substring(at+1):"";if(SafeEvent(code))w.WriteLine(code);}}var gameRoot=Path.Combine(Root,"PrivateGameLogs");if(Directory.Exists(gameRoot)){int count=0;foreach(var log in Directory.GetFiles(gameRoot,"stderr.log",SearchOption.AllDirectories).OrderByDescending(x=>File.GetLastWriteTimeUtc(x)).Take(3)){var e=zip.CreateEntry("juego/metricas-"+(count++)+".log");using(var writer=new StreamWriter(e.Open()))foreach(var line in File.ReadLines(log).Where(MetricLine).Take(60000))writer.WriteLine(line);}}var entry=zip.CreateEntry("estado.json");using(var w=new StreamWriter(entry.Open()))w.Write("{\"launcher\":\""+Product.Version+"\",\"schema\":2,\"engine\":\""+Catalog.Get(Config.Engine).Id+"\",\"engineFile\":\""+Config.EngineExe+"\",\"engineSha256\":\""+EngineHash()+"\",\"api\":\""+Config.Backend+"\",\"scale\":"+Config.Scale+",\"aspect\":\""+(Config.Aspect=="16:9"?"16:9":"4:3")+"\",\"output\":\""+Config.OutputRes+"\",\"filter\":\""+Config.Filter+"\",\"vsync\":"+(Config.VSync?"true":"false")+",\"mode\":\""+Config.Mode+"\",\"monitor\":\""+Config.Monitor+"\",\"note\":\"ajustes guardados al exportar; los de cada partida estan en juego/metricas-N.log\",\"privatePaths\":false,\"gameLogs\":false,\"saves\":false}");}return dst;}
 }
 public static class Files {
  public static string Hash(string p){using(var f=new FileStream(p,FileMode.Open,FileAccess.Read,FileShare.Read))return Hash(f,null,CancellationToken.None);}
  public static string Hash(Stream f,Action<int> progress,CancellationToken ct){f.Position=0;using(var sha=SHA256.Create()){var b=new byte[1<<20];long read=0;int n,prev=-1;while((n=f.Read(b,0,b.Length))>0){ct.ThrowIfCancellationRequested();sha.TransformBlock(b,0,n,b,0);read+=n;int v=(int)(read*100/f.Length);if(v!=prev&&progress!=null){progress(v);prev=v;}}sha.TransformFinalBlock(new byte[0],0,0);return BitConverter.ToString(sha.Hash).Replace("-","").ToLowerInvariant();}}
  public static string Child(string root,string relative){if(String.IsNullOrWhiteSpace(relative)||Path.IsPathRooted(relative)||relative.Contains(":")||relative.Split('/','\\').Any(s=>s==".."||s=="."||s==""))throw new InvalidDataException("Ruta interna no válida.");var r=Path.GetFullPath(root).TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;var p=Path.GetFullPath(Path.Combine(r,relative));if(!p.StartsWith(r,StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("Ruta fuera del destino.");return p;}
  public static void NoLinks(string p){var d=new DirectoryInfo(Path.GetFullPath(p));while(d!=null){if(d.Exists&&(d.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("No se admite un destino con enlaces de directorio.");d=d.Parent;}}
 }
 public class Disc : IDisposable {
  public FileStream Stream;public string System,Boot,Version,Serial,Volume;
  public class Entry {public string Name;public uint Lba,Size;}
  public List<Entry> Entries=new List<Entry>();
  byte[] Read(long pos,int len){if(pos<0||len<0||pos+len>Stream.Length)throw new InvalidDataException("La imagen contiene un rango fuera de sus límites.");Stream.Position=pos;var b=new byte[len];int n=0,r;while(n<len&&(r=Stream.Read(b,n,len-n))>0)n+=r;if(n!=len)throw new EndOfStreamException();return b;}
  static uint U(byte[]b,int i){if(i<0||i+4>b.Length)throw new InvalidDataException();return BitConverter.ToUInt32(b,i);}
  public Disc(string path,bool inherit=false){try{Stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read|(inherit?FileShare.Inheritable:0));if(Stream.Length<17*2048)throw new InvalidDataException("Imagen demasiado corta; se requiere ISO9660 de sectores de 2048 bytes.");var p=Read(16*2048,2048);if(p[0]!=1||Encoding.ASCII.GetString(p,1,5)!="CD001")throw new InvalidDataException("No es una ISO9660 compatible. BIN/CUE no se convierte automáticamente.");Volume=Encoding.ASCII.GetString(p,40,32).Trim();uint lba=U(p,158),len=U(p,166);if(len>8*1024*1024)throw new InvalidDataException("Directorio ISO excesivo.");var root=Read((long)lba*2048,(int)len);for(int i=0;i<root.Length;){int n=root[i];if(n==0){i=((i/2048)+1)*2048;continue;}if(n<34||i+n>root.Length||root[i+32]>n-33)throw new InvalidDataException("Directorio ISO dañado.");int nl=root[i+32];if(nl>0&&root[i+33]>1&&(root[i+25]&2)==0){var name=Encoding.ASCII.GetString(root,i+33,nl).Split(';')[0];if(name.Contains("/")||name.Contains("\\")||name.Contains(":")||name=="..")throw new InvalidDataException("Nombre ISO inseguro.");var e=new Entry{Name=name,Lba=U(root,i+2),Size=U(root,i+10)};if((long)e.Lba*2048+e.Size>Stream.Length)throw new InvalidDataException("Archivo ISO fuera de límites.");Entries.Add(e);}i+=n;}var cnf=Get("SYSTEM.CNF");if(cnf.Size>65536)throw new InvalidDataException("SYSTEM.CNF no válido.");System=Encoding.ASCII.GetString(Read((long)cnf.Lba*2048,(int)cnf.Size));var m=Regex.Match(System,@"(?im)^\s*BOOT2\s*=\s*cdrom0:[\\/]([^;\r\n]+)");if(!m.Success)throw new InvalidDataException("No hay BOOT2 compatible.");Boot=m.Groups[1].Value.Trim();if(Boot.Contains("..")||Boot.Contains("/")||Boot.Contains("\\")||Boot.Contains(":"))throw new InvalidDataException("BOOT2 no válido.");Version=Regex.Match(System,@"(?im)^\s*VER\s*=\s*([^\r\n]+)").Groups[1].Value.Trim();Serial=Boot.Replace("_","-").Replace(".","");Get(Boot);}catch{Dispose();throw;}}
  public Entry Get(string n){var e=Entries.FirstOrDefault(x=>String.Equals(x.Name,n,StringComparison.OrdinalIgnoreCase));if(e==null)throw new InvalidDataException("Falta el archivo requerido en la ISO.");return e;}
  public string Verify(Action<int> progress,CancellationToken ct){string hash=Files.Hash(Stream,progress,ct);if(Stream.Length!=Catalog.IsoBytes||hash!=Catalog.IsoHash||Serial!="SLUS-20001"||Version!="2.00")throw new InvalidDataException("ISO no compatible: se admite únicamente el volcado NTSC-U 2.00 verificado del manifiesto.");return hash;}
  public void ExtractElf(string dst){var e=Get(Boot);if(e.Size!=2873728)throw new InvalidDataException("ELF no compatible.");var data=Read((long)e.Lba*2048,(int)e.Size);if(data[0]!=0x7f||Encoding.ASCII.GetString(data,1,3)!="ELF"||data[4]!=1||data[5]!=1||BitConverter.ToUInt16(data,18)!=8)throw new InvalidDataException("ELF MIPS no válido.");using(var f=new FileStream(dst,FileMode.CreateNew))f.Write(data,0,data.Length);if(Files.Hash(dst)!=Catalog.ElfHash)throw new InvalidDataException("El ELF no coincide con el manifiesto.");}
  public void Dispose(){if(Stream!=null){Stream.Dispose();Stream=null;}}
 }
 [DataContract] public class Installation {
  [DataMember] public int Schema=1;
  [DataMember] public string State, IsoPath,IsoHash,ElfHash,Serial="SLUS-20001",DiscVersion="2.00",ContentAbi="ttt-slus20001-v2-1";
  [DataMember] public long IsoLength,IsoWriteTicks;
 }
 // CIERRE DEFINITIVO v0.2.0: tarjetas como en v0.1.0 (vacia local, sin plantilla con datos del juego), migracion y retencion de copias.
 public static class Cards{
  public const int KeepAuto=5;
  public static string CreateEmpty(string path){Directory.CreateDirectory(Path.GetDirectoryName(path));if(File.Exists(path))throw new IOException("Memory card already exists.");var tmp=path+"."+Guid.NewGuid().ToString("N")+".tmp";using(var f=new FileStream(tmp,FileMode.CreateNew)){var b=Enumerable.Repeat((byte)255,528*256).ToArray();for(int i=0;i<64;i++)f.Write(b,0,b.Length);f.Flush(true);}if(new FileInfo(tmp).Length!=Catalog.CardBytes){File.Delete(tmp);throw new InvalidDataException("Incomplete initial card");}File.Move(tmp,path);return path;}
  public static string Resolve(string configured,string root,bool create){var saves=Path.Combine(root,"Saves");
   if(!String.IsNullOrEmpty(configured)&&File.Exists(configured))return configured;
   if(!String.IsNullOrEmpty(configured)){var n=Path.GetFileName(configured);if(!String.IsNullOrEmpty(n)&&n.EndsWith(".ps2",StringComparison.OrdinalIgnoreCase)){var local=Path.Combine(saves,n);if(File.Exists(local))return local;}}
   foreach(var n in new[]{"Card1.ps2","TP2.ps2"}){var p=Path.Combine(saves,n);if(File.Exists(p))return p;}
   return create?CreateEmpty(Path.Combine(saves,"Card1.ps2")):null;}
  public static int Prune(string dir,string active){if(!Directory.Exists(dir))return 0;var act=String.IsNullOrEmpty(active)?"":Path.GetFullPath(active);int n=0;
   foreach(var f in Directory.GetFiles(dir,"Auto-*.ps2").OrderByDescending(x=>Path.GetFileName(x),StringComparer.Ordinal).Skip(KeepAuto)){if(String.Equals(Path.GetFullPath(f),act,StringComparison.OrdinalIgnoreCase))continue;File.Delete(f);if(File.Exists(f+".json"))File.Delete(f+".json");n++;}return n;}
 }
 public class Service {
  public Store Store;public Service(Store s){Store=s;}
  public bool Relaunch;   // la ventana del launcher se cierra al jugar: el juego la vuelve a abrir si hace falta
  public Installation ReadInstall(){var root=Store.Config.Install;if(String.IsNullOrEmpty(root))throw new InvalidOperationException("Seleccione una carpeta y prepare la ISO.");var p=Path.Combine(root,"installation-v1.json");if(!File.Exists(p))throw new InvalidOperationException("El juego aún no está preparado.");var i=Json.Read<Installation>(p);if(i.Schema!=1||i.ContentAbi!="ttt-slus20001-v2-1"||i.State!="ResourcesReady")throw new InvalidOperationException("Preparación pendiente o interrumpida; vuelva a preparar la ISO.");return i;}
  public void Prepare(string iso,string root,Action<int> progress,CancellationToken ct){root=Path.GetFullPath(root);Files.NoLinks(root);var marker=Path.Combine(root,"installation-v1.json");if(Directory.Exists(root)&&Directory.EnumerateFileSystemEntries(root).Any()&&!File.Exists(marker))throw new IOException("Use una carpeta vacía para no sobrescribir archivos personales.");Directory.CreateDirectory(root);if(File.Exists(marker)){var old=Json.Read<Installation>(marker);if(old.Schema!=1||old.ContentAbi!="ttt-slus20001-v2-1")throw new IOException("La carpeta pertenece a otra instalación.");}
   var drive=new DriveInfo(Path.GetPathRoot(root));if(drive.AvailableFreeSpace<64L*1024*1024)throw new IOException("Se requieren al menos 64 MB libres para preparar y verificar.");Store.Event("preparation","started");
   using(var d=new Disc(iso)){d.Verify(progress,ct);var i=new Installation{State="Preparing",IsoPath=Path.GetFullPath(iso),IsoHash=Catalog.IsoHash,IsoLength=d.Stream.Length,IsoWriteTicks=File.GetLastWriteTimeUtc(iso).Ticks};Json.Write(marker,i);var target=Files.Child(root,"resources");if(Directory.Exists(target)){var elf=Files.Child(target,"game.elf");if(!File.Exists(elf)||Files.Hash(elf)!=Catalog.ElfHash)throw new IOException("Recursos existentes dañados: se conservan; elija una nueva carpeta.");}else{var stage=Files.Child(root,"staging-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(stage);d.ExtractElf(Files.Child(stage,"game.elf"));ct.ThrowIfCancellationRequested();Directory.Move(stage,target);}i.State="ResourcesReady";i.ElfHash=Catalog.ElfHash;Json.Write(marker,i);}
   Store.Config.Install=root;Store.Save();Store.Event("preparation","resources_ready");}
  // Everything a new user needs: verify the disc image and, if this computer does not have its engine yet, build it.
  public void PrepareAll(string iso,string root,string workspace,Action<int,bool> progress,CancellationToken ct){
   var e=Catalog.Get(Store.Config.Engine);var dir=FindEngine(e,workspace);CheckEngine(e,dir);Builder.NeedRuntime();
   Prepare(iso,root,v=>progress(v,false),ct);if(!Builder.Ready(e,dir,Store.Config.EngineExe))Builder.Build(Store,workspace,e,Store.Config.EngineExe,iso,v=>progress(v,true),ct);}
  public string FindEngine(EngineInfo e,string workspace){if(!String.IsNullOrEmpty(Store.Config.EngineDirectory)){var d=Path.GetFullPath(Store.Config.EngineDirectory);if(File.Exists(Path.Combine(d,"SDL2.dll")))return d;}if(!String.IsNullOrEmpty(workspace)){var d=Files.Child(workspace,e.Hint);if(File.Exists(Path.Combine(d,"SDL2.dll")))return d;}throw new FileNotFoundException("Faltan archivos del motor. Extraiga de nuevo el paquete completo.");}
  public void CheckEngine(EngineInfo e,string dir){foreach(var pair in e.Files){var p=Files.Child(dir,pair.Key);if(!File.Exists(p)||Files.Hash(p)!=pair.Value)throw new InvalidDataException("Motor o dependencia ausente/modificada: no coincide con el catálogo local verificado.");}}
  public static string Quote(string s){if(s==null||s.IndexOf('\0')>=0||s.IndexOf('\r')>=0||s.IndexOf('\n')>=0)throw new ArgumentException("Ruta no válida.");var b=new StringBuilder("\"");int slash=0;foreach(char c in s){if(c=='\\'){slash++;continue;}if(c=='"'){b.Append('\\',slash*2+1).Append(c);slash=0;continue;}b.Append('\\',slash).Append(c);slash=0;}return b.Append('\\',slash*2).Append('"').ToString();}
  public ProcessStartInfo Plan(string workspace,Installation i,int testFrames=0,string state=null){var c=Store.Config;c.Validate();var e=Catalog.Get(c.Engine);var dir=FindEngine(e,workspace);CheckEngine(e,dir);Builder.NeedRuntime();if(!Builder.Ready(e,dir,c.EngineExe))throw new EngineMissing();if(c.Aspect=="16:9"&&!e.Horplus)throw new InvalidOperationException("Este motor no admite Hor+ verificado.");var elf=Files.Child(c.Install,"resources/game.elf");if(!File.Exists(elf)||Files.Hash(elf)!=Catalog.ElfHash)throw new InvalidDataException("Faltan recursos preparados o están modificados.");var fi=new FileInfo(i.IsoPath);if(!fi.Exists||fi.Length!=i.IsoLength||fi.LastWriteTimeUtc.Ticks!=i.IsoWriteTicks)throw new InvalidDataException("La ISO ha cambiado o no está disponible. Vuelva a verificar/preparar.");var args=new List<string>{NativePaths.ForEngine(elf),"--disc",NativePaths.ForEngine(i.IsoPath),c.Mode=="borderless"?"--fullscreen":"--window"};if(c.Aspect=="16:9")args.AddRange(new[]{"--horplus","--horplus-fsfix"});if(!String.IsNullOrEmpty(c.Card)){CheckCard(c.Card);args.AddRange(new[]{"--memcard",NativePaths.ForEngine(c.Card)});}if(testFrames>0){args.AddRange(new[]{"--run",testFrames.ToString()});if(state!=null)args.AddRange(new[]{"--load-state",NativePaths.ForEngine(state)});}
   var p=new ProcessStartInfo(Path.Combine(dir,c.EngineExe),String.Join(" ",args.Select(Quote))){UseShellExecute=false,WorkingDirectory=dir,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};foreach(var key in p.EnvironmentVariables.Keys.Cast<string>().Where(k=>k.StartsWith("PS2_",StringComparison.OrdinalIgnoreCase)||k.StartsWith("COREGS_",StringComparison.OrdinalIgnoreCase)||k.StartsWith("LLVM_PROFILE",StringComparison.OrdinalIgnoreCase)).ToArray())p.EnvironmentVariables.Remove(key);p.EnvironmentVariables["PS2_BACKEND"]=c.Backend;p.EnvironmentVariables["PS2_GPU_CLUT_O1A"]="on";p.EnvironmentVariables["PS2_GPU_DECODE_BATCH"]="on";p.EnvironmentVariables["PS2_GPU_CLUT_O1B"]="on";p.EnvironmentVariables["PS2_GPU_CLUT_O1B_WAYS"]="32";p.EnvironmentVariables["PS2_BENCH"]="2,3";p.EnvironmentVariables["PS2_VU0_MODE"]="on";p.EnvironmentVariables["PS2_PACER_MODE"]="interpolated";p.EnvironmentVariables["PS2_PACER_RATEFIX"]="1";p.EnvironmentVariables["PS2_PACER_TARGET_MS"]="70";if(state!=null)throw new InvalidOperationException("IronGS no admite estados guardados.");var cache=Path.Combine(Store.Root,"IronGSCache");Directory.CreateDirectory(cache);c.EngineEnv(p.EnvironmentVariables,NativePaths.ForEngine(cache));if(c.CheatsActive){var ini=Path.Combine(Store.Root,"ironcheats.ini");File.WriteAllText(ini,c.CheatsText(),new UTF8Encoding(false));p.EnvironmentVariables["PS2_IRONCHEATS"]=NativePaths.ForEngine(ini);}
   IronMenu.Write(Store);p.EnvironmentVariables["PS2_IRONMENU"]=IronMenu.PathOf(Store);if(Relaunch)p.EnvironmentVariables["PS2_IRONMENU_LAUNCHER"]=IronMenu.Command(workspace,Store.Root);return p;}
  public async Task<NativeChild> Launch(string workspace,int testFrames=0,string state=null){var i=ReadInstall();var disc=await Task.Run(delegate{var d=new Disc(i.IsoPath,true);try{d.Verify(null,CancellationToken.None);return d;}catch{d.Dispose();throw;}});try{var p=Plan(workspace,i,testFrames,state);if(!String.IsNullOrEmpty(Store.Config.Card)&&!Store.Config.CheatsActive)BackupCard(Store.Config.Card);var dir=Path.Combine(Store.Root,"PrivateGameLogs",DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,6));Directory.CreateDirectory(dir);var process=NativeSpawn.Start(p,dir);Store.Event("execution","started_"+Store.Config.Engine);process.Monitor=Task.Run(delegate{process.WaitForExit();Store.Event("execution","exit_"+process.ExitCode);});return process;}finally{disc.Dispose();}}
  public static void CheckCard(string path){if(!File.Exists(path)||new FileInfo(path).Length!=Catalog.CardBytes)throw new InvalidDataException("Tarjeta no válida: debe ser .ps2 de 8.650.752 bytes (528 × 16.384). No se modifica.");using(var f=new FileStream(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){} }
  // Copias de seguridad: las automaticas las hace cada partida; las manuales no se borran solas nunca.
  public string ManualBackup(string path){CheckCard(path);var dir=Path.Combine(Store.Root,"Backups");Directory.CreateDirectory(dir);var dst=Path.Combine(dir,"Manual-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fff")+"-"+Guid.NewGuid().ToString("N").Substring(0,6)+".ps2");File.Copy(path,dst,false);Json.Write(dst+".json",new Backup{Schema=1,Hash=Files.Hash(dst),Bytes=Catalog.CardBytes});Store.Event("memory","backup_created");return dst;}
  public List<BackupInfo> Backups(){var dir=Path.Combine(Store.Root,"Backups");if(!Directory.Exists(dir))return new List<BackupInfo>();return Directory.GetFiles(dir,"*.ps2").Where(f=>new FileInfo(f).Length==Catalog.CardBytes&&File.Exists(f+".json")).Select(f=>new BackupInfo{Path=f,Manual=!System.IO.Path.GetFileName(f).StartsWith("Auto-"),When=Stamp(f)}).OrderByDescending(b=>b.When).ToList();}
  static DateTime Stamp(string f){var m=Regex.Match(System.IO.Path.GetFileName(f),@"-(\d{8}-\d{6})-");DateTime d;return m.Success&&DateTime.TryParseExact(m.Groups[1].Value,"yyyyMMdd-HHmmss",System.Globalization.CultureInfo.InvariantCulture,System.Globalization.DateTimeStyles.AssumeUniversal,out d)?d:File.GetLastWriteTime(f);}
  // Restaurar nunca pisa nada: la copia pasa a una tarjeta nueva y la partida actual queda en Saves y tambien como copia.
  public string Restore(string backup){var old=Store.Config.Card;var fresh=RestoreAsNew(backup);if(!String.IsNullOrEmpty(old)&&File.Exists(old))ManualBackup(old);Store.Config.Card=fresh;Store.Save();return fresh;}
  public void DeleteBackup(string path){var dir=Path.GetFullPath(Path.Combine(Store.Root,"Backups"))+Path.DirectorySeparatorChar;var p=Path.GetFullPath(path);if(!p.StartsWith(dir,StringComparison.OrdinalIgnoreCase)||!p.EndsWith(".ps2",StringComparison.OrdinalIgnoreCase)||String.Equals(p,Path.GetFullPath(String.IsNullOrEmpty(Store.Config.Card)?"-":Store.Config.Card),StringComparison.OrdinalIgnoreCase))throw new InvalidOperationException("Not a backup.");File.Delete(p);if(File.Exists(p+".json"))File.Delete(p+".json");Store.Event("memory","backup_deleted");}
  public string NewCard(){var dir=Path.Combine(Store.Root,"Saves");Directory.CreateDirectory(dir);var p=Path.Combine(dir,"MemoryCard-"+Guid.NewGuid().ToString("N").Substring(0,8)+".ps2");using(var f=new FileStream(p,FileMode.CreateNew)){var b=Enumerable.Repeat((byte)255,528*256).ToArray();for(int i=0;i<64;i++)f.Write(b,0,b.Length);f.Flush(true);}Store.Event("memory","created_blank_format_in_game");return p;}
  public string BackupCard(string path){CheckCard(path);var dir=Path.Combine(Store.Root,"Backups");Directory.CreateDirectory(dir);var dst=Path.Combine(dir,"Auto-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss-fff")+"-"+Guid.NewGuid().ToString("N").Substring(0,6)+".ps2");File.Copy(path,dst,false);Json.Write(dst+".json",new Backup{Schema=1,Hash=Files.Hash(dst),Bytes=Catalog.CardBytes});Store.Event("memory","backup_created");if(Cards.Prune(dir,Store.Config.Card)>0)Store.Event("memory","old_automatic_backups_pruned");return dst;}
  public string RestoreAsNew(string backup){CheckCard(backup);var meta=Json.Read<Backup>(backup+".json");if(meta.Schema!=1||meta.Bytes!=Catalog.CardBytes||meta.Hash!=Files.Hash(backup))throw new InvalidDataException("Copia sin manifiesto válido o hash incorrecto.");var dir=Path.Combine(Store.Root,"Saves");Directory.CreateDirectory(dir);var dst=Path.Combine(dir,"Restored-"+Guid.NewGuid().ToString("N").Substring(0,8)+".ps2");File.Copy(backup,dst,false);Store.Event("memory","restored_to_new_card");return dst;}
 }
 public class BackupInfo{public string Path;public bool Manual;public DateTime When;}
 [DataContract] public class Backup{[DataMember]public int Schema;[DataMember]public string Hash;[DataMember]public long Bytes;}
 // File handles belong to the child after CreateProcess. Closing the launcher cannot break a pipe or stall stderr.
 public static class NativeSpawn {
  [StructLayout(LayoutKind.Sequential)]struct SA{public int size;public IntPtr descriptor;[MarshalAs(UnmanagedType.Bool)]public bool inherit;}
  [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]struct SI{public int size;public string reserved,desktop,title;public int x,y,cx,cy,charsX,charsY,fill,flags;public short show,reserved2;public IntPtr r2,input,output,error;}
  [StructLayout(LayoutKind.Sequential)]struct PI{public IntPtr process,thread;public int pid,tid;}
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern IntPtr CreateFile(string name,uint access,uint share,ref SA sa,uint creation,uint attrs,IntPtr template);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern bool CreateProcess(string app,StringBuilder command,IntPtr pa,IntPtr ta,bool inherit,uint flags,IntPtr environment,string directory,ref SI startup,out PI info);
  [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr h);
  public static NativeChild Start(ProcessStartInfo p,string logs){Directory.CreateDirectory(logs);var sa=new SA{size=Marshal.SizeOf(typeof(SA)),inherit=true};var handles=new List<IntPtr>();IntPtr env=IntPtr.Zero;try{Func<string,uint,uint,IntPtr> open=(name,access,create)=>{var h=CreateFile(name,access,1,ref sa,create,0x80,IntPtr.Zero);if(h==new IntPtr(-1))throw new System.ComponentModel.Win32Exception();handles.Add(h);return h;};var si=new SI{size=Marshal.SizeOf(typeof(SI)),flags=0x100,input=open("NUL",0x80000000,3),output=open(Path.Combine(logs,"stdout.log"),0x40000000,1),error=open(Path.Combine(logs,"stderr.log"),0x40000000,1)};var keys=p.EnvironmentVariables.Keys.Cast<string>().OrderBy(x=>x,StringComparer.OrdinalIgnoreCase);env=Marshal.StringToHGlobalUni(String.Join("\0",keys.Select(k=>k+"="+p.EnvironmentVariables[k]))+"\0\0");PI pi;if(!CreateProcess(p.FileName,new StringBuilder(Service.Quote(p.FileName)+" "+p.Arguments),IntPtr.Zero,IntPtr.Zero,true,0x08000400,env,p.WorkingDirectory,ref si,out pi))throw new System.ComponentModel.Win32Exception();CloseHandle(pi.thread);return new NativeChild(pi.pid,pi.process);}finally{foreach(var h in handles)CloseHandle(h);if(env!=IntPtr.Zero)Marshal.FreeHGlobal(env);}}
 }
 public sealed class NativeChild {
  Microsoft.Win32.SafeHandles.SafeFileHandle handle;public int Id{get;private set;}public Task Monitor;
  public NativeChild(int id,IntPtr h){Id=id;handle=new Microsoft.Win32.SafeHandles.SafeFileHandle(h,true);}
  [DllImport("kernel32.dll")]static extern uint WaitForSingleObject(Microsoft.Win32.SafeHandles.SafeFileHandle h,uint ms);
  [DllImport("kernel32.dll")]static extern bool GetExitCodeProcess(Microsoft.Win32.SafeHandles.SafeFileHandle h,out uint code);
  public bool WaitForExit(int timeout=-1){var r=WaitForSingleObject(handle,timeout<0?0xffffffffu:(uint)timeout);if(r==0xffffffff)throw new System.ComponentModel.Win32Exception();return r==0;}
  public bool HasExited{get{return WaitForExit(0);}}
  public int ExitCode{get{uint code;if(!GetExitCodeProcess(handle,out code))throw new System.ComponentModel.Win32Exception();return unchecked((int)code);}}
 }
 public static class NativePaths {
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]static extern uint GetShortPathName(string path,StringBuilder output,uint count);
  public static string ForEngine(string path){path=Path.GetFullPath(path);if(path.All(c=>c<=127))return path;var b=new StringBuilder(32768);uint n=GetShortPathName(path,b,(uint)b.Capacity);if(n==0||n>=b.Capacity||b.ToString().Any(c=>c>127))throw new IOException("El motor actual no admite esta ruta Unicode y Windows no ofrece un alias corto. Use para los archivos del juego una ruta con caracteres ASCII; el launcher no modifica el motor ni la ISO.");return b.ToString();}
 }
}
