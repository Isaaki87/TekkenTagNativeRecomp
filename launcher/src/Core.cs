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

[assembly: System.Reflection.AssemblyTitle("Tekken Tag Native Recomp")]
[assembly: System.Reflection.AssemblyVersion("0.1.0.0")]
[assembly: System.Reflection.AssemblyProduct("TekkenTagNativeRecomp")]
[assembly: System.Reflection.AssemblyInformationalVersion("0.1.0")]
[assembly: System.Reflection.AssemblyCompany("TekkenTagNativeRecomp project")]
[assembly: System.Reflection.AssemblyFileVersion("0.1.0.0")]
namespace TekkenTagNativeRecomp.Launcher {
 [DataContract] public class Settings {
  [DataMember] public int Schema=1;
  [DataMember] public string Install="", Engine="f61e", EngineDirectory="", Aspect="4:3", Mode="borderless", Profile="Original", Card="", Background="";
  [DataMember] public int Scale=1;
  [DataMember] public string Language="",InstallName="Installation";
  [DataMember] public string Backend="vulkan", Output="auto";
  [DataMember] public bool CloseOnPlay=true, PadNavigation=true;
  public void Validate(){if(!Regex.IsMatch(InstallName??"",@"^Installation(?:-[a-f0-9]{8})?$"))InstallName="Installation";if(Backend!="vulkan"&&Backend!="d3d12")Backend="vulkan";if(!new[]{"auto","960x720","1280x720","1920x1080","2560x1440"}.Contains(Output))Output="auto";if(Schema!=1)throw new InvalidDataException("Versión de configuración no compatible; se conserva el archivo original."); if(Scale<1||Scale>3)Scale=1; if(Aspect!="4:3"&&Aspect!="16:9")Aspect="4:3";if(Mode!="window"&&Mode!="borderless")Mode="borderless";if(!Catalog.Engines.Any(e=>e.Id==Engine)){Engine="f61e";Aspect="4:3";}if(!Catalog.Get(Engine).Horplus)Aspect="4:3";}
 }
 [DataContract] public class EngineInfo {
  [DataMember] public string Id,Name,Hint,Notes;
  [DataMember] public bool Experimental,Horplus;
  [DataMember] public Dictionary<string,string> Files;
  public override string ToString(){return Name+(Experimental?" · experimental":" · referencia");}
 }
 public static class Catalog {
  public const string IsoHash="b6b7286de3f23f67659f25c42a681a0681ee988b35bbd139356f8ac0d9398956", ElfHash="8057ac6ffcdbe86f1956804797be85fca808811bf9ceb5e9e8dac1e4b05f889a";
  public const string CardHash="262618984df7f3e8a9e61eff204ac40c242d421c503eb1e13371679e494a45cd";
  public const long IsoBytes=634030080,CardBytes=8650752;
  public const string EngineExe="TekkenTagNativeRecompEngine.exe";
  public static EngineInfo[] Engines=Json.Resource<EngineInfo[]>("engines.json");
  public static EngineInfo Get(string id){var e=Engines.FirstOrDefault(x=>x.Id==id);if(e==null)throw new InvalidDataException("Motor no reconocido.");return e;}
 }
 public static class Json {
  public static T Read<T>(string p){using(var f=File.OpenRead(p))return (T)new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).ReadObject(f);}
  public static T Resource<T>(string name){using(var s=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream(name)){if(s==null)throw new FileNotFoundException("Falta recurso del launcher.");return (T)new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).ReadObject(s);}}
  public static void Write<T>(string p,T obj){Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(p)));var tmp=p+"."+Guid.NewGuid().ToString("N")+".tmp";using(var f=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){new DataContractJsonSerializer(typeof(T),new DataContractJsonSerializerSettings{UseSimpleDictionaryFormat=true}).WriteObject(f,obj);f.Flush(true);}if(File.Exists(p))File.Replace(tmp,p,p+".previous");else File.Move(tmp,p);}
 }
 public class Store {
  public readonly string Root;public Settings Config;public bool ConfigBlocked;
  public Store(string root){Root=Path.GetFullPath(root);Directory.CreateDirectory(Root);Directory.CreateDirectory(Path.Combine(Root,"Logs"));var p=Path.Combine(Root,"settings-v1.json");try{Config=File.Exists(p)?Json.Read<Settings>(p):new Settings();Config.Validate();}catch{Config=new Settings();ConfigBlocked=true;Event("config","unreadable_preserved");}Event("startup","launcher_1_0");}
  public void Save(){if(ConfigBlocked)throw new InvalidOperationException("Configuración anterior no compatible. Elija otro directorio de datos o restaure una copia; no se sobrescribe.");Config.Validate();Json.Write(Path.Combine(Root,"settings-v1.json"),Config);Event("config","saved");}
  public void Event(string group,string code){lock(this){File.AppendAllText(Path.Combine(Root,"Logs",group+".log"),DateTime.UtcNow.ToString("o")+" "+Regex.Replace(code,"[^a-zA-Z0-9_.:-]","_")+Environment.NewLine,Encoding.UTF8);}}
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
 public class Service {
  public Store Store;public Service(Store s){Store=s;}
  public Installation ReadInstall(){var root=Store.Config.Install;if(String.IsNullOrEmpty(root))throw new InvalidOperationException("Seleccione una carpeta y prepare la ISO.");var p=Path.Combine(root,"installation-v1.json");if(!File.Exists(p))throw new InvalidOperationException("El juego aún no está preparado.");var i=Json.Read<Installation>(p);if(i.Schema!=1||i.ContentAbi!="ttt-slus20001-v2-1"||i.State!="ResourcesReady")throw new InvalidOperationException("Preparación pendiente o interrumpida; vuelva a preparar la ISO.");return i;}
  public void Prepare(string iso,string root,Action<int> progress,CancellationToken ct){root=Path.GetFullPath(root);Files.NoLinks(root);var marker=Path.Combine(root,"installation-v1.json");if(Directory.Exists(root)&&Directory.EnumerateFileSystemEntries(root).Any()&&!File.Exists(marker))throw new IOException("Use una carpeta vacía para no sobrescribir archivos personales.");Directory.CreateDirectory(root);if(File.Exists(marker)){var old=Json.Read<Installation>(marker);if(old.Schema!=1||old.ContentAbi!="ttt-slus20001-v2-1")throw new IOException("La carpeta pertenece a otra instalación.");}
   var drive=new DriveInfo(Path.GetPathRoot(root));if(drive.AvailableFreeSpace<64L*1024*1024)throw new IOException("Se requieren al menos 64 MB libres para preparar y verificar.");Store.Event("preparation","started");
   using(var d=new Disc(iso)){d.Verify(progress,ct);var i=new Installation{State="Preparing",IsoPath=Path.GetFullPath(iso),IsoHash=Catalog.IsoHash,IsoLength=d.Stream.Length,IsoWriteTicks=File.GetLastWriteTimeUtc(iso).Ticks};Json.Write(marker,i);var target=Files.Child(root,"resources");if(Directory.Exists(target)){var elf=Files.Child(target,"game.elf");if(!File.Exists(elf)||Files.Hash(elf)!=Catalog.ElfHash)throw new IOException("Recursos existentes dañados: se conservan; elija una nueva carpeta.");}else{var stage=Files.Child(root,"staging-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(stage);d.ExtractElf(Files.Child(stage,"game.elf"));ct.ThrowIfCancellationRequested();Directory.Move(stage,target);}i.State="ResourcesReady";i.ElfHash=Catalog.ElfHash;Json.Write(marker,i);}
   Store.Config.Install=root;Store.Save();Store.Event("preparation","resources_ready");}
  public string FindEngine(EngineInfo e,string workspace){if(!String.IsNullOrEmpty(Store.Config.EngineDirectory)){var d=Path.GetFullPath(Store.Config.EngineDirectory);if(File.Exists(Path.Combine(d,Catalog.EngineExe)))return d;}if(!String.IsNullOrEmpty(workspace)){var d=Files.Child(workspace,e.Hint);if(File.Exists(Path.Combine(d,Catalog.EngineExe)))return d;}throw new FileNotFoundException("Falta el motor local. Seleccione su carpeta. La conversión pública y la descarga de motores no están disponibles.");}
  public void CheckEngine(EngineInfo e,string dir){foreach(var pair in e.Files){var p=Files.Child(dir,pair.Key);if(!File.Exists(p)||Files.Hash(p)!=pair.Value)throw new InvalidDataException("Motor o dependencia ausente/modificada: no coincide con el catálogo local verificado.");}}
  public static string Quote(string s){if(s==null||s.IndexOf('\0')>=0||s.IndexOf('\r')>=0||s.IndexOf('\n')>=0)throw new ArgumentException("Ruta no válida.");var b=new StringBuilder("\"");int slash=0;foreach(char c in s){if(c=='\\'){slash++;continue;}if(c=='"'){b.Append('\\',slash*2+1).Append(c);slash=0;continue;}b.Append('\\',slash).Append(c);slash=0;}return b.Append('\\',slash*2).Append('"').ToString();}
  public ProcessStartInfo Plan(string workspace,Installation i,int testFrames=0,string state=null){var c=Store.Config;c.Validate();var e=Catalog.Get(c.Engine);var dir=FindEngine(e,workspace);CheckEngine(e,dir);if(c.Aspect=="16:9"&&!e.Horplus)throw new InvalidOperationException("Este motor no admite Hor+ verificado.");var elf=Files.Child(c.Install,"resources/game.elf");if(!File.Exists(elf)||Files.Hash(elf)!=Catalog.ElfHash)throw new InvalidDataException("Faltan recursos preparados o están modificados.");var fi=new FileInfo(i.IsoPath);if(!fi.Exists||fi.Length!=i.IsoLength||fi.LastWriteTimeUtc.Ticks!=i.IsoWriteTicks)throw new InvalidDataException("La ISO ha cambiado o no está disponible. Vuelva a verificar/preparar.");var args=new List<string>{NativePaths.ForEngine(elf),"--disc",NativePaths.ForEngine(i.IsoPath),c.Mode=="borderless"?"--fullscreen":"--window"};if(c.Aspect=="16:9")args.AddRange(new[]{"--horplus","--horplus-fsfix"});if(!String.IsNullOrEmpty(c.Card)){CheckCard(c.Card);args.AddRange(new[]{"--memcard",NativePaths.ForEngine(c.Card)});}if(testFrames>0){args.AddRange(new[]{"--run",testFrames.ToString()});if(state!=null)args.AddRange(new[]{"--load-state",NativePaths.ForEngine(state)});}
   var p=new ProcessStartInfo(Path.Combine(dir,Catalog.EngineExe),String.Join(" ",args.Select(Quote))){UseShellExecute=false,WorkingDirectory=dir,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};foreach(var key in p.EnvironmentVariables.Keys.Cast<string>().Where(k=>k.StartsWith("PS2_",StringComparison.OrdinalIgnoreCase)||k.StartsWith("LLVM_PROFILE",StringComparison.OrdinalIgnoreCase)).ToArray())p.EnvironmentVariables.Remove(key);p.EnvironmentVariables["PS2_BACKEND"]=c.Backend;if(c.Output!="auto")p.EnvironmentVariables["PS2_OUTPUT_SIZE"]=c.Output;p.EnvironmentVariables["PS2_GPU_CLUT_O1A"]="on";p.EnvironmentVariables["PS2_GPU_DECODE_BATCH"]="on";p.EnvironmentVariables["PS2_GPU_CLUT_O1B"]="on";p.EnvironmentVariables["PS2_GPU_CLUT_O1B_WAYS"]="32";p.EnvironmentVariables["PS2_BENCH"]="2,3";p.EnvironmentVariables["PS2_VU0_MODE"]="on";p.EnvironmentVariables["PS2_PACER_MODE"]="interpolated";p.EnvironmentVariables["PS2_PACER_RATEFIX"]="1";p.EnvironmentVariables["PS2_PACER_TARGET_MS"]="70";p.EnvironmentVariables["PS2_SCALE"]=c.Scale.ToString();return p;
  }
  public async Task<NativeChild> Launch(string workspace,int testFrames=0,string state=null){var i=ReadInstall();var disc=await Task.Run(delegate{var d=new Disc(i.IsoPath,true);try{d.Verify(null,CancellationToken.None);return d;}catch{d.Dispose();throw;}});try{var p=Plan(workspace,i,testFrames,state);PruneGameLogs(20);var dir=Path.Combine(Store.Root,"GameLogs",DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,6));Directory.CreateDirectory(dir);var process=NativeSpawn.Start(p,dir);Store.Event("execution","started_"+Store.Config.Engine);process.Monitor=Task.Run(delegate{process.WaitForExit();Store.Event("execution","exit_"+process.ExitCode);});return process;}finally{disc.Dispose();}}
  public static void CheckCard(string path){if(!File.Exists(path)||new FileInfo(path).Length!=Catalog.CardBytes)throw new InvalidDataException("Tarjeta no válida: debe ser .ps2 de 8.650.752 bytes (528 × 16.384). No se modifica.");using(var f=new FileStream(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){} }
  public void PruneGameLogs(int keep){var d=Path.Combine(Store.Root,"GameLogs");if(!Directory.Exists(d))return;foreach(var old in Directory.GetDirectories(d).OrderByDescending(x=>Path.GetFileName(x),StringComparer.Ordinal).Skip(keep-1)){try{if(Regex.IsMatch(Path.GetFileName(old),@"^\d{8}-\d{6}-[a-f0-9]{6}$"))Directory.Delete(old,true);}catch{}}}
  // Crea la tarjeta vacia solo si no existe; una tarjeta existente nunca se abre para escritura, trunca, reinicializa ni sustituye.
  public static string EnsureCard(string path){if(File.Exists(path))return path;Directory.CreateDirectory(Path.GetDirectoryName(path));var temporary=path+"."+Guid.NewGuid().ToString("N")+".tmp";using(var f=new FileStream(temporary,FileMode.CreateNew)){var b=Enumerable.Repeat((byte)255,528*256).ToArray();for(int i=0;i<64;i++)f.Write(b,0,b.Length);f.Flush(true);}File.Move(temporary,path);return path;}
  public string NewCard(){var dir=Path.Combine(Store.Root,"Saves");Directory.CreateDirectory(dir);var p=Path.Combine(dir,"MemoryCard-"+Guid.NewGuid().ToString("N").Substring(0,8)+".ps2");using(var f=new FileStream(p,FileMode.CreateNew)){var b=Enumerable.Repeat((byte)255,528*256).ToArray();for(int i=0;i<64;i++)f.Write(b,0,b.Length);f.Flush(true);}Store.Event("memory","created_blank_format_in_game");return p;}
 }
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
