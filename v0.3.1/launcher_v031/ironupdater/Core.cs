// SPDX-License-Identifier: MIT
// IronUpdater: actualizaciones desde GitHub Releases para cualquier port. No conoce el juego: todo lo propio del producto esta en
// product.json, que se incrusta al compilar (asi el repositorio oficial no se puede cambiar editando un archivo).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Runtime.Serialization;
using System.Runtime.Serialization.Json;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace IronUpdater {
 // Key es la clave del texto que ve el usuario; el mensaje tecnico va al registro.
 public class UpdateException : Exception { public readonly string Key; public UpdateException(string key,string message,Exception inner=null):base(message,inner){Key=key;} }

 public sealed class SemVersion : IComparable<SemVersion> {
  public int Major,Minor,Patch;public string Pre,Text;
  static readonly Regex Shape=new Regex(@"^v?(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})\.(0|[1-9]\d{0,8})(?:-([0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*))?(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?\z",RegexOptions.CultureInvariant);
  public static bool TryParse(string text,out SemVersion v) {
   v=null;var m=Shape.Match(text??"");if(!m.Success)return false;
   var pre=m.Groups[4].Value;if(pre.Split('.').Any(x=>x.Length>1&&x[0]=='0'&&x.All(Digit)))return false;
   v=new SemVersion{Major=int.Parse(m.Groups[1].Value),Minor=int.Parse(m.Groups[2].Value),Patch=int.Parse(m.Groups[3].Value),Pre=pre};v.Text=v.Major+"."+v.Minor+"."+v.Patch+(pre==""?"":"-"+pre);return true;
  }
  static bool Digit(char c){return c>='0'&&c<='9';}
  public static SemVersion Parse(string text){SemVersion v;if(!TryParse(text,out v))throw new InvalidDataException("Invalid semantic version");return v;}
  public int CompareTo(SemVersion b) {
   int c=Major.CompareTo(b.Major);if(c!=0)return c;c=Minor.CompareTo(b.Minor);if(c!=0)return c;c=Patch.CompareTo(b.Patch);if(c!=0)return c;
   if(Pre==b.Pre)return 0;if(Pre=="")return 1;if(b.Pre=="")return -1;
   var x=Pre.Split('.');var y=b.Pre.Split('.');
   for(int i=0;i<Math.Min(x.Length,y.Length);i++){bool n=x[i].All(Digit),m=y[i].All(Digit);
    if(n&&m){c=x[i].Length.CompareTo(y[i].Length);if(c==0)c=String.CompareOrdinal(x[i],y[i]);}else if(n!=m)c=n?-1:1;else c=String.CompareOrdinal(x[i],y[i]);if(c!=0)return c;}
   return x.Length.CompareTo(y.Length);
  }
 }

 [DataContract] public class Product {
  [DataMember] public string Id,Name,Owner,Repository;
  [DataMember] public string Asset;          // nombre exacto del ZIP; {version} se sustituye por la version de la publicacion
  [DataMember] public string[] Manifests;    // manifiestos SHA-256 admitidos, por orden; {asset} es el nombre del ZIP
  [DataMember] public string Launcher,Updater,HealthCheck;
  [DataMember] public string[] Required;     // archivos sin los que un paquete no vale
  [DataMember] public string[] Protected;    // carpetas del usuario: nunca se lee ni se escribe en ellas
  [DataMember] public string[] Forbidden;    // extensiones que un paquete no puede traer (contenido del juego)
  [DataMember] public bool AllowPrerelease;
  [DataMember] public long MaxBytes;
  public string Page{get{return "https://github.com/"+Owner+"/"+Repository+"/releases";}}
  public string Api{get{return "https://api.github.com/repos/"+Owner+"/"+Repository+"/releases?per_page=30";}}
  public static Product Load(){using(var s=Assembly.GetExecutingAssembly().GetManifestResourceStream("product.json"))return Check(Json.Read<Product>(s));}
  public static Product Check(Product p){
   if(!Regex.IsMatch(p.Owner??"",@"^[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})\z")||!Regex.IsMatch(p.Repository??"",@"^[A-Za-z0-9_.-]{1,100}\z")||p.Repository.Trim('.')==""||!(p.Asset??"").Contains("{version}")||p.Manifests==null||p.Manifests.Length==0||p.MaxBytes<=0||p.Required==null||p.Protected==null||p.Forbidden==null)throw new InvalidDataException("Invalid product.json");
   return p;}
 }
 public static class Json {
  public static T Read<T>(Stream s){return (T)new DataContractJsonSerializer(typeof(T)).ReadObject(s);}
  public static T Read<T>(byte[] b){using(var s=new MemoryStream(b))return Read<T>(s);}
  public static byte[] Write<T>(T v){using(var s=new MemoryStream()){new DataContractJsonSerializer(typeof(T)).WriteObject(s,v);return s.ToArray();}}
 }

 [DataContract] public class Asset {
  [DataMember(Name="name")] public string Name;[DataMember(Name="size")] public long Size;[DataMember(Name="digest")] public string Digest;[DataMember(Name="browser_download_url")] public string Url;
 }
 [DataContract] public class Release {
  [DataMember(Name="tag_name")] public string Tag;[DataMember(Name="body")] public string Body;
  [DataMember(Name="draft")] public bool Draft;[DataMember(Name="prerelease")] public bool Prerelease;[DataMember(Name="assets")] public Asset[] Assets;
  public SemVersion Version;public Asset Zip,Manifest;
  // Novedades en texto sencillo. Si la publicacion trae apartados «### Español» y «### English», solo el del idioma pedido.
  public string Notes(string lang){
   var t=(Body??"").Replace("\r","");if(t.Length>20000)t=t.Substring(0,20000)+"…";
   var parts=Regex.Split(t,@"(?m)^#{1,6}[ \t]*(English|Español)[ \t]*$");string want=lang=="es"?"Español":"English";
   for(int i=1;i+1<parts.Length;i+=2)if(parts[i]==want){t=parts[i+1];break;}
   t=Regex.Replace(t,@"(?m)^#{1,6}[ \t]*","");t=Regex.Replace(t,@"!?\[([^\]\n]*)\]\([^)\n]*\)","$1");t=t.Replace("**","").Replace("`","");t=Regex.Replace(t,@"(?m)^[ \t]*[-*][ \t]+","• ");
   t=Regex.Replace(t,@"(?<=\S)\n[ \t]*(?=[^\s•])"," ");   // las publicaciones cortan las lineas a mano
   return Regex.Replace(t,@"\n{3,}","\n\n").Trim();}
 }

 public static class Net {
  // Solo la API y las descargas del repositorio oficial; las redirecciones de GitHub, solo a su propio almacen.
  public static bool Allowed(Product p,Uri u,bool redirect){
   if(u.Scheme!="https"||!u.IsDefaultPort||u.UserInfo!="")return false;var repo="/"+p.Owner+"/"+p.Repository+"/releases";
   if(u.Host=="api.github.com")return u.AbsolutePath.Equals("/repos"+repo,StringComparison.OrdinalIgnoreCase);
   if(u.Host=="github.com")return u.AbsolutePath.StartsWith(repo+"/download/",StringComparison.OrdinalIgnoreCase)&&!u.AbsolutePath.Contains("..")&&u.AbsolutePath.IndexOf('%')<0;
   return redirect&&u.Host.EndsWith(".githubusercontent.com",StringComparison.Ordinal);}
  static Uri Real(Uri u){
#if IRONUPDATER_TEST
   var root=Environment.GetEnvironmentVariable("IRONUPDATER_TEST_ROOT");if(!String.IsNullOrEmpty(root))return new Uri(root+"/"+u.Host+u.PathAndQuery);   // solo en los ejecutables de prueba
#endif
   return u;}
  static HttpWebResponse Open(Product p,string url,CancellationToken ct,out HttpWebRequest used){
   ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12|(SecurityProtocolType)12288;
   Uri u;if(!Uri.TryCreate(url,UriKind.Absolute,out u))throw new UpdateException("server","bad address");
   for(int hop=0;hop<5;hop++){
    if(!Allowed(p,u,hop>0))throw new UpdateException("notOfficial","address outside the official repository: "+u.Host);
    var q=(HttpWebRequest)WebRequest.Create(Real(u));q.UserAgent="IronUpdater/1.0";q.AllowAutoRedirect=false;q.Timeout=15000;q.ReadWriteTimeout=20000;if(u.Host=="api.github.com")q.Accept="application/vnd.github+json";
    var r=(HttpWebResponse)q.GetResponse();int code=(int)r.StatusCode;
    if(code==200){used=q;return r;}
    var to=r.Headers["Location"];r.Close();if(code<300||code>399||String.IsNullOrEmpty(to))throw new UpdateException("server","HTTP "+code);
    u=new Uri(u,to);}
   throw new UpdateException("server","too many redirects");}
  static Exception Explain(Exception x,CancellationToken ct){
   if(x is UpdateException)return x;if(ct.IsCancellationRequested)return new UpdateException("canceled","canceled");
   var w=x as WebException;if(w!=null&&w.Response!=null){int c=(int)((HttpWebResponse)w.Response).StatusCode;return new UpdateException(c==403||c==429?"limited":"server","HTTP "+c,x);}
   if(w!=null||x is IOException)return new UpdateException("offline",x.Message,x);return x;}
  // Lee la respuesta entera en «to». Nunca mas de «max» bytes; «size» (si se conoce) debe cumplirse exactamente.
  public static void Get(Product p,string url,Stream to,long max,long size,Action<long> progress,CancellationToken ct){
   try{HttpWebRequest q;using(var r=Open(p,url,ct,out q))using(ct.Register(q.Abort))using(var s=r.GetResponseStream()){
     long expect=size>=0?size:r.ContentLength,n=0;if(expect>max)throw new UpdateException("badSize","response too large");
     var b=new byte[1<<16];int k;while((k=s.Read(b,0,b.Length))>0){ct.ThrowIfCancellationRequested();n+=k;if(n>max||size>=0&&n>size)throw new UpdateException("badSize","more data than announced");try{to.Write(b,0,k);}catch(IOException x){throw new UpdateException("noSpace",x.Message,x);}if(progress!=null)progress(n);}
     if(expect>=0&&n!=expect)throw new UpdateException("interrupted","received "+n+" of "+expect);}
   }catch(Exception x){var e=Explain(x,ct);if(e==x)throw;throw e;}}
  public static byte[] Bytes(Product p,string url,long max,long size,CancellationToken ct){using(var m=new MemoryStream()){Get(p,url,m,max,size,null,ct);return m.ToArray();}}
 }

 public static class Catalog {
  // La mayor version estable que sea nueva y este completa (ZIP + manifiesto). null: no hay nada que instalar.
  public static Release Newest(Product p,byte[] json,SemVersion installed){
   Release[] all;try{all=Json.Read<Release[]>(json);}catch(Exception x){if(x is SerializationException||x is FormatException||x is System.Xml.XmlException)throw new UpdateException("server","unreadable release list",x);throw;}
   Release best=null;foreach(var r in all??new Release[0]){SemVersion v;
    if(r==null||r.Draft||!SemVersion.TryParse(r.Tag,out v)||!p.AllowPrerelease&&(r.Prerelease||v.Pre!="")||v.CompareTo(installed)<=0||best!=null&&v.CompareTo(best.Version)<=0)continue;
    var files=(r.Assets??new Asset[0]).Where(a=>a!=null&&a.Name!=null).ToArray();var name=p.Asset.Replace("{version}",v.Text);var zip=files.Where(a=>a.Name==name).ToArray();if(zip.Length!=1)continue;
    var man=p.Manifests.Select(m=>files.FirstOrDefault(a=>a.Name==m.Replace("{asset}",name))).FirstOrDefault(a=>a!=null);if(man==null)continue;
    if(!Ours(p,r,zip[0])||!Ours(p,r,man)||zip[0].Size<=0||zip[0].Size>p.MaxBytes)continue;
    r.Version=v;r.Zip=zip[0];r.Manifest=man;best=r;}
   return best;}
  static bool Ours(Product p,Release r,Asset a){Uri u;return Uri.TryCreate(a.Url,UriKind.Absolute,out u)&&Net.Allowed(p,u,false)&&u.AbsolutePath.EndsWith("/releases/download/"+r.Tag+"/"+a.Name,StringComparison.Ordinal);}
  public static Release Check(Product p,SemVersion installed,CancellationToken ct){return Newest(p,Net.Bytes(p,p.Api,4<<20,-1,ct),installed);}
  // «hash  nombre»: debe haber exactamente una linea para el ZIP. Si GitHub publica su propia huella, tiene que coincidir.
  public static string ExpectedHash(Release r,string manifest){
   var h=Sums.Parse(manifest).Where(x=>x.Value==r.Zip.Name).Select(x=>x.Key).ToArray();if(h.Length!=1)throw new UpdateException("badManifest","the manifest does not list the package once");
   if(!String.IsNullOrEmpty(r.Zip.Digest)&&r.Zip.Digest.StartsWith("sha256:")&&!r.Zip.Digest.Substring(7).Equals(h[0],StringComparison.OrdinalIgnoreCase))throw new UpdateException("badManifest","the manifest and GitHub disagree");
   return h[0];}
 }
 public static class Sums {
  public static List<KeyValuePair<string,string>> Parse(string text){var r=new List<KeyValuePair<string,string>>();
   foreach(var l in (text??"").TrimStart('\uFEFF').Split('\n')){var s=l.TrimEnd('\r');if(s.Trim()=="")continue;var m=Regex.Match(s,@"^([0-9a-fA-F]{64}) [ *](\S.*)\z");if(!m.Success)throw new UpdateException("badManifest","unreadable line in the manifest");r.Add(new KeyValuePair<string,string>(m.Groups[1].Value.ToLowerInvariant(),m.Groups[2].Value));}return r;}
  public static string Of(string path){using(var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete,1<<20))using(var s=SHA256.Create())return Hex(s.ComputeHash(f));}
  public static string Hex(byte[] b){return BitConverter.ToString(b).Replace("-","").ToLowerInvariant();}
 }

 [DataContract] public class InstalledVersion {[DataMember] public string Id,Version;}
 [DataContract] public class Entry {[DataMember] public string Path,Old,New;}      // Old nulo: archivo nuevo. New nulo: archivo que desaparece.
 [DataContract] public class Journal {[DataMember] public string State,From,To;[DataMember] public Entry[] Entries;}

 // Todo el trabajo vive en <instalacion>\.ironupdater, en el mismo disco, para que cada cambio sea un simple cambio de nombre.
 public sealed class Installation {
  public const string WorkName=".ironupdater",SumsName="SHA256SUMS.txt",VersionName="version.json";
  public readonly Product P;public readonly string Root,Work,Staging,Backup,JournalPath;
  public Action<string> Step=delegate{};                 // avisos de cada paso; las pruebas lo usan para provocar fallos
  public Installation(Product p,string root){P=p;Root=Path.GetFullPath(root).TrimEnd('\\');if(Root.Length<4)throw new UpdateException("noTarget","refusing a drive root");Work=Path.Combine(Root,WorkName);Staging=Path.Combine(Work,"new");Backup=Path.Combine(Work,"old");JournalPath=Path.Combine(Work,"journal.json");}
  public string At(string rel){return Path.Combine(Root,rel.Replace('/','\\'));}
  public SemVersion Installed(){
   var f=Path.Combine(Root,VersionName);SemVersion v;
   if(File.Exists(f)&&new FileInfo(f).Length<4096){InstalledVersion i=null;try{i=Json.Read<InstalledVersion>(File.ReadAllBytes(f));}catch(SerializationException){}if(i!=null&&i.Id==P.Id&&SemVersion.TryParse(i.Version,out v))return v;}
   var exe=Path.Combine(Root,P.Launcher);if(File.Exists(exe)){var i=FileVersionInfo.GetVersionInfo(exe);if(SemVersion.TryParse(i.FileMajorPart+"."+i.FileMinorPart+"."+i.FileBuildPart,out v))return v;}
   throw new UpdateException("noTarget","no installation in "+Root);}
  public void Log(string s){try{Directory.CreateDirectory(Work);var f=Path.Combine(Work,"ironupdater.log");if(File.Exists(f)&&new FileInfo(f).Length>262144)File.Delete(f);File.AppendAllText(f,DateTime.UtcNow.ToString("o")+" "+s+Environment.NewLine);}catch(IOException){}catch(UnauthorizedAccessException){}}

  // ---- Un solo actualizador por instalacion
  public string MutexName{get{using(var s=SHA256.Create())return @"Local\IronUpdater-"+Sums.Hex(s.ComputeHash(Encoding.UTF8.GetBytes(Root.ToLowerInvariant()))).Substring(0,24);}}
  public bool Busy(){Mutex m;if(!Mutex.TryOpenExisting(MutexName,out m))return false;m.Dispose();return true;}
  public bool Pending{get{return File.Exists(JournalPath);}}

  // ---- Rutas
  static readonly Regex Device=new Regex(@"^(CON|PRN|AUX|NUL|CONIN\$|CONOUT\$|COM[0-9¹²³]|LPT[0-9¹²³])(\..*)?\z",RegexOptions.IgnoreCase|RegexOptions.CultureInvariant);
  public void CheckPath(string rel){
   if(String.IsNullOrEmpty(rel)||rel.Length>180)throw Bad(rel);
   foreach(var s in rel.Split('/'))if(s==""||s=="."||s==".."||s.EndsWith(".")||s.EndsWith(" ")||s.StartsWith(" ")||s.Any(c=>c<32||"<>:\"|?*\\".IndexOf(c)>=0)||Device.IsMatch(s)||Regex.IsMatch(s,@"~\d"))throw Bad(rel);
   var top=rel.Split('/')[0];if(top.Equals(WorkName,StringComparison.OrdinalIgnoreCase)||P.Protected.Any(x=>x.Equals(top,StringComparison.OrdinalIgnoreCase)))throw Bad(rel);
   if(P.Forbidden.Any(x=>rel.EndsWith(x,StringComparison.OrdinalIgnoreCase)))throw Bad(rel);
   if(!Path.GetFullPath(At(rel)).StartsWith(Root+"\\",StringComparison.OrdinalIgnoreCase))throw Bad(rel);}
  static UpdateException Bad(string rel){return new UpdateException("badZip","path not allowed: "+rel);}
  // Un enlace dentro de la instalacion podria llevar la escritura a otro sitio.
  void NoLinks(string rel){for(var p=At(rel);p!=null&&p.Length>Root.Length;p=Path.GetDirectoryName(p))if((File.Exists(p)||Directory.Exists(p))&&(File.GetAttributes(p)&FileAttributes.ReparsePoint)!=0)throw new UpdateException("links","link inside the installation: "+rel);}

  // ---- Descarga
  public string Download(Release r,Action<double> progress,CancellationToken ct){
   Prepare(r.Zip.Size*5);var manifest=Encoding.UTF8.GetString(Net.Bytes(P,r.Manifest.Url,1<<20,-1,ct));var expect=Catalog.ExpectedHash(r,manifest);
   var zip=Path.Combine(Work,"download.zip");File.Delete(zip);
   try{using(var f=new FileStream(zip,FileMode.CreateNew,FileAccess.Write,FileShare.None,1<<16)){Net.Get(P,r.Zip.Url,f,P.MaxBytes,r.Zip.Size,n=>progress((double)n/r.Zip.Size),ct);f.Flush(true);}
    if(Sums.Of(zip)!=expect)throw new UpdateException("badHash","SHA-256 does not match the manifest");
   }catch(IOException x){Try(()=>File.Delete(zip));throw new UpdateException("noSpace",x.Message,x);}catch{Try(()=>File.Delete(zip));throw;}
   return zip;}
  public void Prepare(long need){
   try{Directory.CreateDirectory(Work);if((File.GetAttributes(Work)&FileAttributes.ReparsePoint)!=0)throw new UpdateException("links","work folder is a link");new DirectoryInfo(Work).Attributes|=FileAttributes.Hidden;
    var t=Path.Combine(Root,WorkName+".test");File.WriteAllText(t,"");File.Delete(t);}
   catch(UnauthorizedAccessException x){throw new UpdateException("noWrite",x.Message,x);}catch(IOException x){throw new UpdateException("noWrite",x.Message,x);}
   long free;try{free=new DriveInfo(Path.GetPathRoot(Root)).AvailableFreeSpace;}catch(ArgumentException){return;}   // recurso de red: sin dato
   if(free<need+(64L<<20))throw new UpdateException("noSpace","free "+free+", needed "+need);}

  // ---- Comprobacion y extraccion del paquete. No toca la instalacion.
  public Dictionary<string,string> Unpack(string zip,SemVersion version,Action<double> progress,CancellationToken ct){
   Wipe(Staging);
   try{using(var z=ZipFile.OpenRead(zip)){
     if(z.Entries.Count>5000)throw new UpdateException("badZip","too many entries");
     var marks=z.Entries.Where(e=>e.Name==VersionName&&e.FullName.Split('/').Length<=2).ToArray();if(marks.Length!=1)throw new UpdateException("badZip","no "+VersionName);
     var prefix=marks[0].FullName.Substring(0,marks[0].FullName.Length-VersionName.Length);
     var files=new Dictionary<string,ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);long total=0;
     foreach(var e in z.Entries){
      if(!e.FullName.StartsWith(prefix,StringComparison.Ordinal))throw Bad(e.FullName);var rel=e.FullName.Substring(prefix.Length);
      if(((e.ExternalAttributes>>16)&0xF000)==0xA000)throw Bad(rel+" (link)");
      if(rel==""||rel.EndsWith("/")){if(rel!="")CheckPath(rel.TrimEnd('/'));if(e.Length!=0)throw Bad(rel);continue;}
      CheckPath(rel);if(files.ContainsKey(rel))throw Bad(rel+" (twice)");files.Add(rel,e);total+=e.Length;if(e.Length<0||total>P.MaxBytes*4)throw new UpdateException("badZip","unpacked size over the limit");}
     foreach(var a in files.Keys)foreach(var b in Parents(a))if(files.ContainsKey(b))throw Bad(a);
     foreach(var r in P.Required.Concat(new[]{SumsName,P.Launcher,P.Updater}))if(!files.ContainsKey(r))throw new UpdateException("badZip","missing "+r);
     Prepare(total*2);
     var hashes=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);long done=0;var buffer=new byte[1<<17];
     foreach(var f in files){ct.ThrowIfCancellationRequested();var to=Path.Combine(Staging,f.Key.Replace('/','\\'));Directory.CreateDirectory(Path.GetDirectoryName(to));
      using(var i=f.Value.Open())using(var o=new FileStream(to,FileMode.CreateNew,FileAccess.Write,FileShare.None))using(var s=SHA256.Create()){long n=0;int k;while((k=i.Read(buffer,0,buffer.Length))>0){n+=k;if(n>f.Value.Length)throw new UpdateException("badZip","entry larger than declared");s.TransformBlock(buffer,0,k,null,0);o.Write(buffer,0,k);done+=k;progress(total==0?1:(double)done/total);}
       if(n!=f.Value.Length)throw new UpdateException("badZip","entry shorter than declared");s.TransformFinalBlock(buffer,0,0);o.Flush(true);hashes.Add(f.Key,Sums.Hex(s.Hash));}}
     var list=Sums.Parse(File.ReadAllText(Path.Combine(Staging,SumsName),Encoding.UTF8));var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
     foreach(var l in list){string h;if(!seen.Add(l.Value)||!hashes.TryGetValue(l.Value,out h)||h!=l.Key)throw new UpdateException("badZip","content does not match "+SumsName+": "+l.Value);}
     if(seen.Count!=files.Count-1||seen.Contains(SumsName))throw new UpdateException("badZip","files not listed in "+SumsName);
     InstalledVersion v;try{v=Json.Read<InstalledVersion>(File.ReadAllBytes(Path.Combine(Staging,VersionName)));}catch(SerializationException x){throw new UpdateException("badZip","unreadable "+VersionName,x);}
     if(v.Id!=P.Id||v.Version!=version.Text)throw new UpdateException("badVersion","the package says "+v.Id+" "+v.Version+", expected "+version.Text);
     return hashes;}
   }catch(Exception x){Wipe(Staging);
    if(x is OperationCanceledException)throw new UpdateException("canceled","canceled");if(x is UpdateException)throw;
    if(x is InvalidDataException||x is NotSupportedException||x is EndOfStreamException||x is ArgumentException)throw new UpdateException("badZip",x.Message,x);
    if(x is IOException)throw new UpdateException("noSpace",x.Message,x);throw;}}
  static IEnumerable<string> Parents(string rel){for(int i=rel.LastIndexOf('/');i>0;i=rel.LastIndexOf('/',i-1))yield return rel.Substring(0,i);}

  // ---- Programas abiertos
  public string[] Running(){var r=new List<string>();int me=Process.GetCurrentProcess().Id;
   foreach(var p in Process.GetProcesses())using(p){if(p.Id==me)continue;try{var f=p.MainModule.FileName;if(f.StartsWith(Root+"\\",StringComparison.OrdinalIgnoreCase)&&!f.StartsWith(Work+"\\",StringComparison.OrdinalIgnoreCase))r.Add(Path.GetFileName(f));}catch(System.ComponentModel.Win32Exception){}catch(InvalidOperationException){}}
   return r.ToArray();}

  // ---- Instalacion transaccional: o queda entera la version nueva o vuelve la anterior.
  public void Install(Dictionary<string,string> files,SemVersion version,Action<double> progress){
   if(Pending)throw new UpdateException("recoverFirst","an earlier update is unfinished");
   var from=Installed();var run=Running();if(run.Length>0)throw new UpdateException("inUse",String.Join(", ",run));
   var plan=new List<Entry>();
   foreach(var f in files){CheckPath(f.Key);NoLinks(f.Key);var t=At(f.Key);if(Directory.Exists(t))throw new UpdateException("installFailed","a folder is in the way: "+f.Key);
    var old=File.Exists(t)?Sums.Of(t):null;if(old!=f.Value)plan.Add(new Entry{Path=f.Key,Old=old,New=f.Value});}
   // De la version anterior solo se retira lo que ella misma instalo y nadie ha modificado.
   var sums=At(SumsName);if(File.Exists(sums)){List<KeyValuePair<string,string>> had;try{had=Sums.Parse(File.ReadAllText(sums,Encoding.UTF8));}catch(UpdateException){had=new List<KeyValuePair<string,string>>();}
    foreach(var l in had){if(files.ContainsKey(l.Value))continue;try{CheckPath(l.Value);NoLinks(l.Value);}catch(UpdateException){continue;}var t=At(l.Value);if(File.Exists(t)&&Sums.Of(t)==l.Key&&!plan.Any(x=>x.Path.Equals(l.Value,StringComparison.OrdinalIgnoreCase)))plan.Add(new Entry{Path=l.Value,Old=l.Key});}}
   // version.json y el launcher, al final: hasta entonces siempre hay un launcher que sabe terminar o deshacer.
   plan=plan.OrderBy(x=>x.Path.Equals(P.Launcher,StringComparison.OrdinalIgnoreCase)?2:x.Path.Equals(VersionName,StringComparison.OrdinalIgnoreCase)?1:0).ToList();
   foreach(var x in plan)if(x.Old!=null){try{var a=File.GetAttributes(At(x.Path));if((a&FileAttributes.ReadOnly)!=0)File.SetAttributes(At(x.Path),a&~FileAttributes.ReadOnly);using(new FileStream(At(x.Path),FileMode.Open,FileAccess.ReadWrite,FileShare.None)){}}catch(IOException e){throw new UpdateException("inUse",x.Path,e);}catch(UnauthorizedAccessException e){throw new UpdateException("noWrite",x.Path,e);}}
   Wipe(Backup);var j=new Journal{State="installing",From=from.Text,To=version.Text,Entries=plan.ToArray()};Save(j);Log("installing "+j.From+" -> "+j.To+", "+plan.Count+" files");
   try{
    for(int i=0;i<plan.Count;i++){var x=plan[i];Step("before "+x.Path);var t=At(x.Path);var b=Path.Combine(Backup,x.Path.Replace('/','\\'));var n=Path.Combine(Staging,x.Path.Replace('/','\\'));
     Directory.CreateDirectory(Path.GetDirectoryName(b));Directory.CreateDirectory(Path.GetDirectoryName(t));
     if(x.New==null)File.Move(t,b);else if(x.Old==null)File.Move(n,t);else File.Replace(n,t,b,true);
     Step("after "+x.Path);progress((i+1.0)/(plan.Count+1));}
    foreach(var x in plan)if(x.New!=null&&Sums.Of(At(x.Path))!=x.New)throw new IOException("installed file differs: "+x.Path);
    Step("verify");Health();Step("commit");
    j.State="committed";Save(j);
   }catch(Exception x){Log("failed: "+x);Recover();throw new UpdateException("installFailed",x.Message,x);}
   Step("committed");Finish();progress(1);Log("installed "+j.To);}
  // La version nueva se pone en marcha una vez, sin ventana, antes de darla por buena.
  void Health(){if(String.IsNullOrEmpty(P.HealthCheck))return;
   using(var p=Process.Start(new ProcessStartInfo(At(P.Launcher),P.HealthCheck){UseShellExecute=false,CreateNoWindow=true,WorkingDirectory=Root})){if(!p.WaitForExit(60000)){try{p.Kill();p.WaitForExit(5000);}catch(InvalidOperationException){}throw new IOException("the new version does not answer");}if(p.ExitCode!=0)throw new IOException("the new version reports error "+p.ExitCode);}}
  void Save(Journal j){Directory.CreateDirectory(Work);var t=JournalPath+".tmp";using(var f=new FileStream(t,FileMode.Create,FileAccess.Write,FileShare.None)){var b=Json.Write(j);f.Write(b,0,b.Length);f.Flush(true);}if(File.Exists(JournalPath))File.Replace(t,JournalPath,null);else File.Move(t,JournalPath);}
  // Deshace una instalacion a medias. Se puede repetir las veces que haga falta. Devuelve la version que queda, o null si no habia nada.
  public string Recover(){
   if(!Pending)return null;Journal j;try{j=Json.Read<Journal>(File.ReadAllBytes(JournalPath));}catch(SerializationException x){throw new UpdateException("recoverFailed","unreadable journal",x);}
   if(j.State=="committed"){Finish();return j.To;}
   try{
    foreach(var x in j.Entries.Reverse()){CheckPath(x.Path);NoLinks(x.Path);var t=At(x.Path);var b=Path.Combine(Backup,x.Path.Replace('/','\\'));Step("undo "+x.Path);
     if(x.Old!=null){if(File.Exists(b)){if(File.Exists(t))Again(()=>File.Delete(t));Again(()=>File.Move(b,t));}}
     else if(File.Exists(t)&&Sums.Of(t)==x.New){Again(()=>File.Delete(t));for(var d=Path.GetDirectoryName(t);d.Length>Root.Length&&!Directory.EnumerateFileSystemEntries(d).Any();d=Path.GetDirectoryName(d))Directory.Delete(d);}}
    foreach(var x in j.Entries)if(x.Old!=null&&(!File.Exists(At(x.Path))||Sums.Of(At(x.Path))!=x.Old))throw new IOException("not restored: "+x.Path);
   }catch(Exception x){Log("recovery failed: "+x);throw new UpdateException("recoverFailed",x.Message,x);}
   Finish();Log("restored "+j.From);return j.From;}
  void Finish(){File.Delete(JournalPath);Clean();}
  // Retira los temporales propios. El programa en marcha no se puede borrar a si mismo: lo hace el launcher la proxima vez.
  public void Clean(){if(Pending||!Directory.Exists(Work))return;Try(()=>Wipe(Staging));Try(()=>Wipe(Backup));Try(()=>File.Delete(Path.Combine(Work,"download.zip")));Try(()=>Wipe(Path.Combine(Work,"run")));}
  static void Again(Action a){for(int i=0;;i++){try{a();return;}catch(IOException){if(i==20)throw;}catch(UnauthorizedAccessException){if(i==20)throw;}Thread.Sleep(250);}}   // antivirus: suelta el archivo enseguida
  static void Try(Action a){try{a();}catch(IOException){}catch(UnauthorizedAccessException){}}
  static void Wipe(string d){if(Directory.Exists(d))Directory.Delete(d,true);}
 }
}
