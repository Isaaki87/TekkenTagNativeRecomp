// SPDX-License-Identifier: MIT
// Pruebas de IronUpdater sin Internet: servidor propio en 127.0.0.1 e instalaciones falsas en una carpeta temporal.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Security.AccessControl;
using System.Security.Principal;
using System.Text;
using System.Threading;

namespace IronUpdater {
 public static class Tests {
  static int good,bad;static string root;static Product P;static string Me=Assembly.GetExecutingAssembly().Location;
  static void Ok(bool c,string n){if(c)good++;else{bad++;Console.WriteLine("MAL "+n);}}
  static void Fails(string key,Action a,string n){try{a();Ok(false,n+" (sin error)");}catch(UpdateException x){Ok(x.Key==key,n+" ("+x.Key+": "+x.Message+")");}catch(Exception x){Ok(false,n+" "+x);}}
  static byte[] U(string s){return Encoding.UTF8.GetBytes(s);}
  static string Sha(byte[] b){using(var s=System.Security.Cryptography.SHA256.Create())return Sums.Hex(s.ComputeHash(b));}

  // ---- Paquetes de prueba
  static byte[] Exe(string tag){return File.ReadAllBytes(Me).Concat(U("\n"+tag)).ToArray();}
  static Dictionary<string,byte[]> Files(string v){var d=new Dictionary<string,byte[]>{{"Launcher.exe",Exe("launcher "+v)},{"IronUpdater.exe",U("updater "+v)},{"bin/TekkenTag.exe",U("engine "+v)},{"builder/genera.py",U("g "+v)},{"builder/engine/avx2.part",U("a "+v)},{"builder/engine/sse41.part",U("engine sse "+v)},{"bin/SDL2.dll",U("same")},{"locales/es.json",U("es "+v)},{"locales/en.json",U("en "+v)},{"README.md",U("readme "+v)},{"version.json",U("{\"Id\":\"ttnr\",\"Version\":\""+v+"\"}")}};
   if(v=="1.0.0"){d["viejo/retirado.txt"]=U("old");d["viejo/tocado.txt"]=U("old2");}else d["nuevo/carpeta/archivo.txt"]=U("new");return d;}
  static string SumsOf(Dictionary<string,byte[]> f){return String.Concat(f.Select(x=>Sha(x.Value)+"  "+x.Key+"\n"));}
  static byte[] Zip(IEnumerable<KeyValuePair<string,byte[]>> f,string prefix,Action<ZipArchiveEntry> tweak=null){using(var m=new MemoryStream()){using(var z=new ZipArchive(m,ZipArchiveMode.Create,true))foreach(var x in f){var e=z.CreateEntry(prefix+x.Key);if(tweak!=null)tweak(e);using(var s=e.Open())s.Write(x.Value,0,x.Value.Length);}return m.ToArray();}}
  static byte[] Package(string v,Action<Dictionary<string,byte[]>> edit=null,Action<Dictionary<string,byte[]>> after=null,string prefix="TTNR/",Action<ZipArchiveEntry> tweak=null){var f=Files(v);if(edit!=null)edit(f);f["SHA256SUMS.txt"]=U(SumsOf(f));if(after!=null)after(f);return Zip(f,prefix,tweak);}
  static string Make(string name){var d=Path.Combine(root,name);if(Directory.Exists(d))Directory.Delete(d,true);var f=Files("1.0.0");f["SHA256SUMS.txt"]=U(SumsOf(f));
   foreach(var x in f){var p=Path.Combine(d,x.Key);Directory.CreateDirectory(Path.GetDirectoryName(p));File.WriteAllBytes(p,x.Value);}
   foreach(var x in new[]{"datos/settings-v2.json","datos/Saves/Card1.ps2","datos/Backups/a.ps2","datos/ironmenu.txt","Mi juego.iso","notas mias.txt"}){var p=Path.Combine(d,x);Directory.CreateDirectory(Path.GetDirectoryName(p));File.WriteAllText(p,"del usuario "+x);}
   File.WriteAllText(Path.Combine(d,"viejo/tocado.txt"),"cambiado por el usuario");return d;}
  static string Tree(string d){return String.Join("\n",Directory.EnumerateFiles(d,"*",SearchOption.AllDirectories).Select(x=>x.Substring(d.Length+1).Replace('\\','/')).Where(x=>!x.StartsWith(".ironupdater/")).OrderBy(x=>x,StringComparer.Ordinal).Select(x=>x+" "+Sha(File.ReadAllBytes(Path.Combine(d,x)))));}
  static string Wanted(string before,Dictionary<string,byte[]> f){var keep=before.Split('\n').Select(x=>x.Substring(0,x.Length-65)).Where(x=>x.StartsWith("datos/")||x=="Mi juego.iso"||x=="notas mias.txt"||x=="viejo/tocado.txt");var old=before.Split('\n').ToDictionary(x=>x.Substring(0,x.Length-65));
   return String.Join("\n",keep.Select(x=>old[x]).Concat(f.Select(x=>x.Key+" "+Sha(x.Value))).OrderBy(x=>x.Substring(0,x.Length-65),StringComparer.Ordinal));}
  static Dictionary<string,string> Put(Installation i,byte[] zip,string v){Directory.CreateDirectory(i.Work);var p=Path.Combine(i.Work,"download.zip");File.WriteAllBytes(p,zip);return i.Unpack(p,SemVersion.Parse(v),x=>{},CancellationToken.None);}

  // ---- Servidor
  sealed class Server : IDisposable {
   public readonly TcpListener L=new TcpListener(IPAddress.Loopback,0);public Dictionary<string,Func<NetworkStream,bool>> At=new Dictionary<string,Func<NetworkStream,bool>>();public List<string> Seen=new List<string>();
   public Server(){L.Start();Environment.SetEnvironmentVariable("IRONUPDATER_TEST_ROOT","http://127.0.0.1:"+((IPEndPoint)L.LocalEndpoint).Port);new Thread(Loop){IsBackground=true}.Start();}
   void Loop(){for(;;){TcpClient c;try{c=L.AcceptTcpClient();}catch{return;}ThreadPool.QueueUserWorkItem(_=>{try{using(c)using(var s=c.GetStream()){var b=new StringBuilder();int k;while(!b.ToString().EndsWith("\r\n\r\n")&&(k=s.ReadByte())>=0)b.Append((char)k);var path=b.ToString().Split(' ')[1];lock(Seen)Seen.Add(path);Func<NetworkStream,bool> f;if(!At.TryGetValue(path,out f))f=Status(404);f(s);s.Flush();}}catch{}});}}
   public static Func<NetworkStream,bool> Status(int code,string extra=""){return s=>{var h=U("HTTP/1.1 "+code+" X\r\nContent-Length: 0\r\nConnection: close\r\n"+extra+"\r\n");s.Write(h,0,h.Length);return true;};}
   public static Func<NetworkStream,bool> Body(byte[] b,int send=-1,int stall=0,bool length=true,int pause=0){return s=>{var h=U("HTTP/1.1 200 OK\r\n"+(length?"Content-Length: "+b.Length+"\r\n":"")+"Connection: close\r\n\r\n");s.Write(h,0,h.Length);int n=send<0?b.Length:send;for(int i=0;i<n;i+=4096){s.Write(b,i,Math.Min(4096,n-i));if(pause>0)Thread.Sleep(pause);}s.Flush();if(stall>0)Thread.Sleep(stall);return true;};}
   public void Dispose(){L.Stop();}
  }
  const string Repo="/Isaaki87/TekkenTagNativeRecomp/releases";
  static string Name(string v){return "TekkenTagNativeRecomp-v"+v+"-win64.zip";}
  static string AssetJson(string tag,string name,long size,string digest=null,string url=null){return "{\"name\":\""+name+"\",\"size\":"+size+(digest==null?"":",\"digest\":\"sha256:"+digest+"\"")+",\"browser_download_url\":\""+(url??"https://github.com"+Repo+"/download/"+tag+"/"+name)+"\"}";}
  static string Rel(string v,long size=10,string flags="",string assets=null,string body="Notas"){return "{\"tag_name\":\"v"+v+"\",\"body\":\""+body+"\",\"draft\":"+(flags=="draft"?"true":"false")+",\"prerelease\":"+(flags=="pre"?"true":"false")+",\"assets\":["+(assets??AssetJson("v"+v,Name(v),size)+","+AssetJson("v"+v,Name(v)+".sha256",100))+"]}";}
  static void Publish(Server s,string v,byte[] zip,string manifest=null,string digest=null){s.At["/api.github.com/repos"+Repo+"?per_page=30"]=Server.Body(U("["+Rel(v,0,"",AssetJson("v"+v,Name(v),zip.Length,digest)+","+AssetJson("v"+v,Name(v)+".sha256",100))+"]"));
   s.At["/github.com"+Repo+"/download/v"+v+"/"+Name(v)+".sha256"]=Server.Body(U(manifest??Sha(zip)+"  "+Name(v)+"\n"));s.At["/github.com"+Repo+"/download/v"+v+"/"+Name(v)]=Server.Status(302,"Location: https://release-assets.githubusercontent.com/x/"+v+"?sig=1\r\n");s.At["/release-assets.githubusercontent.com/x/"+v+"?sig=1"]=Server.Body(zip);}

  static string Pick(string json,string installed="1.0.0"){var r=Catalog.Newest(P,U(json),SemVersion.Parse(installed));return r==null?"-":r.Version.Text;}
  static void Versions(){
   var o="0.0.9 0.1.0-alpha 0.1.0-alpha.1 0.1.0-alpha.beta 0.1.0-beta 0.1.0-beta.2 0.1.0-beta.11 0.1.0-rc.1 0.1.0 0.2.2 0.2.10 0.3.0-rc.1 0.3.0 0.3.1 0.10.0 1.0.0 1.0.1 10.0.0".Split(' ');
   for(int i=0;i<o.Length;i++)for(int j=0;j<o.Length;j++)Ok(Math.Sign(SemVersion.Parse(o[i]).CompareTo(SemVersion.Parse(o[j])))==Math.Sign(i.CompareTo(j)),"orden "+o[i]+" "+o[j]);
   Ok(SemVersion.Parse("v0.3.0+build.5").CompareTo(SemVersion.Parse("0.3.0"))==0,"metadatos");SemVersion v;foreach(var x in new[]{"","v","0.3","0.3.0.1","01.0.0","0.3.0-","0.3.0-01","0.3.0 ","0.3.0\n","99999999999.0.0","V0.3.0","0.3.x",null})Ok(!SemVersion.TryParse(x,out v),"no es version: "+x);}
  static void Addresses(){
   foreach(var x in new[]{"https://github.com"+Repo+"/download/v1/a.zip","https://api.github.com/repos"+Repo+"?per_page=30"})Ok(Net.Allowed(P,new Uri(x),false),x);
   foreach(var x in new[]{"http://github.com"+Repo+"/download/v1/a.zip","https://github.com/otro/TekkenTagNativeRecomp/releases/download/v1/a.zip","https://github.com.evil.example"+Repo+"/download/v1/a.zip","https://github.com:444"+Repo+"/download/v1/a.zip","https://u@github.com"+Repo+"/download/v1/a.zip","https://github.com"+Repo+"/download/../../../../otro/x.zip","https://github.com"+Repo+"/download/%2e%2e/x.zip","https://release-assets.githubusercontent.com/x","https://raw.githubusercontent.com/x","file:///c:/x.zip","https://api.github.com/repos/otro/otro/releases"})Ok(!Net.Allowed(P,new Uri(x),false),"fuera "+x);
   Ok(Net.Allowed(P,new Uri("https://release-assets.githubusercontent.com/x"),true)&&!Net.Allowed(P,new Uri("https://evilgithubusercontent.com/x"),true)&&!Net.Allowed(P,new Uri("http://release-assets.githubusercontent.com/x"),true),"redireccion");}
  static void Selection(){
   Ok(Pick("["+Rel("1.0.1")+","+Rel("1.2.0")+","+Rel("1.1.0")+"]")=="1.2.0","la mayor aunque no sea la primera");Ok(Pick("["+Rel("1.10.0")+","+Rel("1.9.0")+"]")=="1.10.0","orden numerico");Ok(Pick("["+Rel("1.0.0")+","+Rel("0.9.0")+"]")=="-","ni igual ni anterior");
   Ok(Pick("["+Rel("2.0.0",10,"draft")+","+Rel("1.1.0")+"]")=="1.1.0","borrador");Ok(Pick("["+Rel("2.0.0",10,"pre")+","+Rel("2.0.0-rc.1")+","+Rel("1.1.0")+"]")=="1.1.0","solo estables");P.AllowPrerelease=true;Ok(Pick("["+Rel("2.0.0-rc.1",10,"pre")+","+Rel("1.1.0")+"]")=="2.0.0-rc.1","canal de pruebas");P.AllowPrerelease=false;
   Ok(Pick("["+Rel("2.0.0",10,"",AssetJson("v2.0.0",Name("2.0.0"),10))+","+Rel("1.1.0")+"]")=="1.1.0","sin manifiesto");Ok(Pick("["+Rel("2.0.0",10,"",AssetJson("v2.0.0",Name("1.9.0"),10)+","+AssetJson("v2.0.0",Name("1.9.0")+".sha256",10))+"]")=="-","ZIP de otra version");
   Ok(Pick("["+Rel("2.0.0",10,"",AssetJson("v2.0.0",Name("2.0.0"),10,null,"https://evil.example/a.zip")+","+AssetJson("v2.0.0",Name("2.0.0")+".sha256",10))+"]")=="-","ZIP en otro sitio");Ok(Pick("["+Rel("2.0.0",10,"",AssetJson("v2.0.0",Name("2.0.0"),10,null,"https://github.com"+Repo+"/download/v1.0.0/"+Name("2.0.0"))+","+AssetJson("v2.0.0",Name("2.0.0")+".sha256",10))+"]")=="-","ZIP de otra publicacion");
   Ok(Pick("["+Rel("2.0.0",P.MaxBytes+1)+"]")=="-","demasiado grande");Ok(Pick("["+Rel("2.0.0",10,"",AssetJson("v2.0.0",Name("2.0.0"),10)+","+AssetJson("v2.0.0","SHA256SUMS.txt",10))+"]")=="2.0.0","manifiesto comun");Ok(Pick("[]")=="-"&&Pick("[null,{\"tag_name\":\"latest\"}]")=="-","vacia o rara");
   foreach(var x in new[]{"{","","<html>","{\"message\":\"Not Found\"}"}){var y=x;Fails("server",()=>{if(Pick(y)=="-"&&y.StartsWith("{\"m"))throw new UpdateException("server","objeto");},"respuesta rota "+x);}
   var r=new Release{Zip=new Asset{Name="a.zip",Digest="sha256:"+new string('A',64)}};var h=new string('a',64);Ok(Catalog.ExpectedHash(r,h+"  a.zip\r\n"+new string('b',64)+" *b.zip\n")==h,"manifiesto");Ok(Catalog.ExpectedHash(r,"\uFEFF"+h+" *a.zip")==h,"manifiesto con BOM");
   foreach(var x in new[]{"",h+"  otro.zip",h+"  a.zip\n"+h+"  a.zip",h+" a.zip","xx  a.zip",new string('b',64)+"  a.zip","<html>"}){var y=x;Fails("badManifest",()=>Catalog.ExpectedHash(r,y),"manifiesto malo "+x.Length);}
   var n=new Release{Body="## v1 — X\r\n\r\n### English\r\n\r\nThis **is**\r\nnew.\r\n\r\n- **One:** a `b`\r\n  more [link](https://x)\r\n- Two\r\n\r\n### Español\r\n\r\nEsto es nuevo.\r\n"};Ok(n.Notes("es")=="Esto es nuevo.","notas es: "+n.Notes("es"));Ok(n.Notes("en")=="This is new.\n\n• One: a b more link\n• Two","notas en: "+n.Notes("en"));Ok(new Release().Notes("es")==""&&new Release{Body="Solo texto"}.Notes("es")=="Solo texto","notas sin apartados");}
  static void Packages(){
   var i=new Installation(P,Make("zip"));var before=Tree(i.Root);Action<string,string,byte[]> no=(k,n,pk)=>{Fails(k,()=>Put(i,pk,"1.1.0"),n);Ok(!Directory.Exists(i.Staging)&&Tree(i.Root)==before&&!i.Pending,"sin rastro: "+n);};
   Ok(Put(i,Package("1.1.0"),"1.1.0").Count==13,"paquete bueno");Ok(Put(i,Package("1.1.0",null,null,""),"1.1.0").Count==13,"sin carpeta raiz");
   foreach(var x in new[]{"../fuera.txt","bin/../../fuera.txt","/abs.txt","C:/x.txt","C:x.txt","a\\..\\..\\b.txt","bin\\x.dll","a//b.txt","./a.txt","bin/a.txt:flujo","CON","bin/nul.txt","bin/COM1.dll","a./b.txt","a /b.txt","LAUNCH~1.EXE","datos/Saves/Card1.ps2","DATOS/x.txt","datos/settings-v2.json",".ironupdater/journal.json",".IronUpdater/run/x.exe","juego.iso","resources/game.elf","x.PS2"}){var y=x;no("badZip","ruta "+x,Package("1.1.0",f=>f[y]=U("mal")));}
   {var k=Package("1.1.0",f=>f["a@@b"]=U("mal"));for(int n=0;n+3<k.Length;n++)if(k[n]=='a'&&k[n+1]=='@'&&k[n+2]=='@'&&k[n+3]=='b')k[n+1]=1;no("badZip","caracter de control",k);}
   no("badZip","fuera de la carpeta raiz",Zip(Files("1.1.0").Concat(new Dictionary<string,byte[]>{{"SHA256SUMS.txt",U(SumsOf(Files("1.1.0")))}}).Select(x=>new KeyValuePair<string,byte[]>("TTNR/"+x.Key,x.Value)).Concat(new Dictionary<string,byte[]>{{"otro.txt",U("x")}}),""));
   no("badZip","enlace",Package("1.1.0",null,null,"TTNR/",e=>{if(e.Name=="README.md")e.ExternalAttributes=unchecked((int)0xA1FF0000);}));
   no("badZip","nombre repetido",Package("1.1.0",f=>f["readme.MD"]=U("otra")));no("badZip","archivo y carpeta con el mismo nombre",Package("1.1.0",f=>f["README.md/x"]=U("otra")));
   foreach(var x in new[]{"Launcher.exe","IronUpdater.exe","builder/engine/sse41.part","version.json"}){var y=x;no("badZip","falta "+x,Package("1.1.0",f=>f.Remove(y)));}
   no("badZip","sin sumas",Package("1.1.0",null,f=>f.Remove("SHA256SUMS.txt")));no("badZip","no listado",Package("1.1.0",null,f=>f["extra.dll"]=U("x")));no("badZip","listado y ausente",Package("1.1.0",null,f=>f.Remove("README.md")));no("badZip","contenido cambiado",Package("1.1.0",null,f=>f["README.md"]=U("cambiado")));
   no("badVersion","otra version",Package("1.2.0"));no("badVersion","version anterior",Package("1.0.0"));no("badVersion","otro producto",Package("1.1.0",f=>f["version.json"]=U("{\"Id\":\"tekken4\",\"Version\":\"1.1.0\"}")));no("badZip","version ilegible",Package("1.1.0",f=>f["version.json"]=U("???")));
   no("badZip","no es un ZIP",U("<html>error</html>"));var z=Package("1.1.0");no("badZip","ZIP cortado",z.Take(z.Length/2).ToArray());var c=(byte[])z.Clone();for(int k=2000;k<2100;k++)c[k]^=0x55;no("badZip","bytes dañados",c);
   var max=P.MaxBytes;P.MaxBytes=100000;no("badZip","bomba",Package("1.1.0",f=>f["cero.txt"]=new byte[3000000]));P.MaxBytes=max;}
  static void Install(){
   var f=Files("1.1.0");f["SHA256SUMS.txt"]=U(SumsOf(f));var zip=Zip(f,"TTNR/");var i=new Installation(P,Make("instala"));var before=Tree(i.Root);var same=File.GetLastWriteTimeUtc(i.At("bin/SDL2.dll"));File.SetAttributes(i.At("README.md"),FileAttributes.ReadOnly);var steps=new List<string>();i.Step=s=>steps.Add(s);
   i.Install(Put(i,zip,"1.1.0"),SemVersion.Parse("1.1.0"),x=>{});Ok(Tree(i.Root)==Wanted(before,f),"instalada, con lo del usuario intacto");Ok(i.Installed().Text=="1.1.0"&&!i.Pending&&!Directory.Exists(i.Backup)&&!File.Exists(Path.Combine(i.Work,"download.zip")),"sin restos");
   Ok(!steps.Contains("before bin/SDL2.dll")&&File.GetLastWriteTimeUtc(i.At("bin/SDL2.dll"))==same,"lo que no cambia no se toca");Ok(!File.Exists(i.At("viejo/retirado.txt"))&&File.ReadAllText(i.At("viejo/tocado.txt"))=="cambiado por el usuario","retira lo suyo, respeta lo modificado");
   Ok(steps.IndexOf("before Launcher.exe")>steps.IndexOf("after version.json")&&steps.IndexOf("after version.json")>steps.IndexOf("after IronUpdater.exe"),"el launcher, el ultimo");
   // Error en cada paso: vuelve la version anterior, byte a byte. Y cierre brusco en cada paso, tambien durante la recuperacion.
   var all=steps.Where(s=>s!="committed").ToArray();
   foreach(var s in all){var at=s;var d=new Installation(P,Make("falla"));var b=Tree(d.Root);d.Step=x=>{if(x==at)throw new IOException("provocado");};Fails("installFailed",()=>d.Install(Put(d,zip,"1.1.0"),SemVersion.Parse("1.1.0"),x=>{}),"error en "+at);Ok(Tree(d.Root)==b&&!d.Pending&&d.Installed().Text=="1.0.0","recuperada tras "+at);}
   var w=Path.Combine(root,"paquete.zip");File.WriteAllBytes(w,zip);
   foreach(var s in steps){var d=new Installation(P,Make("corte"));var b=Tree(d.Root);Child("--corta",d.Root,w,s);bool whole=s=="committed";Ok(d.Pending&&File.Exists(d.At("Launcher.exe")),"siempre queda un launcher: "+s);
    if(!whole){Child("--recupera",d.Root,w,"undo README.md");Ok(d.Pending,"recuperacion cortada: "+s);}var v=d.Recover();Ok(v==(whole?"1.1.0":"1.0.0")&&Tree(d.Root)==(whole?Wanted(b,f):b)&&!d.Pending&&d.Recover()==null,"tras corte en "+s+": "+v);}
   // Archivos en uso, programa abierto, enlaces, salud y permisos.
   {var d=new Installation(P,Make("uso"));var b=Tree(d.Root);var n=Put(d,zip,"1.1.0");using(new FileStream(d.At("bin/TekkenTag.exe"),FileMode.Open,FileAccess.Read,FileShare.Read))Fails("inUse",()=>d.Install(n,SemVersion.Parse("1.1.0"),x=>{}),"archivo en uso");Ok(Tree(d.Root)==b&&!d.Pending,"en uso: nada cambia");
    using(var q=Process.Start(new ProcessStartInfo(d.At("Launcher.exe"),"--duerme"){UseShellExecute=false})){Thread.Sleep(500);Fails("inUse",()=>d.Install(n,SemVersion.Parse("1.1.0"),x=>{}),"programa abierto");q.Kill();q.WaitForExit();}Ok(Tree(d.Root)==b,"abierto: nada cambia");}
   {var d=new Installation(P,Make("enlace"));var o=Path.Combine(root,"ajena");Directory.CreateDirectory(o);Directory.Delete(d.At("locales"),true);using(var q=Process.Start(new ProcessStartInfo("cmd.exe","/c mklink /J \""+d.At("locales")+"\" \""+o+"\""){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true}))q.WaitForExit();Fails("links",()=>d.Install(Put(d,zip,"1.1.0"),SemVersion.Parse("1.1.0"),x=>{}),"carpeta enlazada");Ok(!Directory.EnumerateFileSystemEntries(o).Any(),"nada fuera de la instalacion");Directory.Delete(d.At("locales"));}
   {var d=new Installation(P,Make("salud"));var b=Tree(d.Root);var h=Package("1.1.0",x=>x["salud.txt"]=U("7"));Fails("installFailed",()=>d.Install(Put(d,h,"1.1.0"),SemVersion.Parse("1.1.0"),x=>{}),"la version nueva no arranca");Ok(Tree(d.Root)==b&&!d.Pending,"y vuelve la anterior");}
   {var d=new Installation(P,Make("permiso"));var di=new DirectoryInfo(d.Root);var a=di.GetAccessControl();var rule=new FileSystemAccessRule(WindowsIdentity.GetCurrent().User,FileSystemRights.CreateFiles|FileSystemRights.CreateDirectories,AccessControlType.Deny);a.AddAccessRule(rule);di.SetAccessControl(a);try{Fails("noWrite",()=>d.Prepare(1),"carpeta sin permiso");}finally{a.RemoveAccessRule(rule);di.SetAccessControl(a);}Fails("noSpace",()=>d.Prepare(1L<<50),"sin espacio");}
   Fails("noTarget",()=>new Installation(P,Path.Combine(root,"nada")).Installed(),"sin instalacion");Fails("noTarget",()=>new Installation(P,"C:\\"),"raiz del disco");
   {var d=new Installation(P,Make("antigua"));File.Delete(d.At("version.json"));File.Delete(d.At("SHA256SUMS.txt"));Ok(d.Installed()!=null,"version leida del launcher");d.Install(Put(d,zip,"1.1.0"),SemVersion.Parse("1.1.0"),x=>{});Ok(d.Installed().Text=="1.1.0"&&File.Exists(d.At("viejo/retirado.txt")),"sin sumas antiguas no se retira nada");}
   {var d=new Installation(P,Make("diario"));Directory.CreateDirectory(d.Work);File.WriteAllText(d.JournalPath,"???");Fails("recoverFailed",()=>d.Recover(),"diario ilegible");File.WriteAllText(d.JournalPath,"{\"State\":\"installing\",\"From\":\"1.0.0\",\"To\":\"1.1.0\",\"Entries\":[{\"Path\":\"../../x\",\"Old\":null,\"New\":\"a\"}]}");Fails("recoverFailed",()=>d.Recover(),"diario con ruta ajena");}}
  static void Child(string mode,params string[] a){using(var p=Process.Start(new ProcessStartInfo(Me,mode+" "+String.Join(" ",a.Select(Program.Quote))){UseShellExecute=false}))p.WaitForExit();}
  static void Network(){using(var s=new Server()){
    var zip=Package("1.1.0");var i=new Installation(P,Make("red"));var before=Tree(i.Root);var ct=CancellationToken.None;Func<Release> check=()=>Catalog.Check(P,i.Installed(),ct);Action get=()=>i.Download(check(),x=>{},ct);var api="/api.github.com/repos"+Repo+"?per_page=30";var file="/release-assets.githubusercontent.com/x/1.1.0?sig=1";var first="/github.com"+Repo+"/download/v1.1.0/"+Name("1.1.0");
    Publish(s,"1.1.0",zip,null,Sha(zip));double last=0;var p=i.Download(check(),x=>{if(x<last)last=99;else last=x;},ct);Ok(File.ReadAllBytes(p).SequenceEqual(zip)&&last==1,"descarga con redireccion y progreso");
    Action<string,string> no=(k,n)=>{Fails(k,get,n);Ok(!File.Exists(Path.Combine(i.Work,"download.zip"))&&Tree(i.Root)==before,"sin rastro: "+n);};
    s.At[file]=Server.Body(zip,zip.Length/2);no("interrupted","descarga cortada");s.At[file]=Server.Body(zip,zip.Length/2,0,false);no("interrupted","cortada sin tamaño anunciado");s.At[file]=Server.Body(zip);get();Ok(true,"y el reintento funciona");
    var c=(byte[])zip.Clone();c[c.Length/2]^=1;s.At[file]=Server.Body(c);no("badHash","un bit cambiado");s.At[file]=Server.Body(zip.Concat(new byte[10]).ToArray());no("badSize","mas grande de lo anunciado");s.At[file]=Server.Body(U("<html>"));no("interrupted","otra cosa en lugar del ZIP");s.At[file]=Server.Body(zip);
    Publish(s,"1.1.0",zip,Sha(c)+"  "+Name("1.1.0"));no("badHash","manifiesto de otro archivo");Publish(s,"1.1.0",zip,null,Sha(c));no("badManifest","manifiesto y GitHub no coinciden");Publish(s,"1.1.0",zip,"nada");no("badManifest","manifiesto ilegible");Publish(s,"1.1.0",zip);s.At.Remove(first+".sha256");no("server","manifiesto que no esta");Publish(s,"1.1.0",zip);
    foreach(var to in new[]{"https://evil.example/a.zip","http://release-assets.githubusercontent.com/a","https://github.com/otro/repo/releases/download/v1/a.zip","file:///c:/windows/win.ini"}){s.At[first]=Server.Status(302,"Location: "+to+"\r\n");no("notOfficial","redireccion a "+to);}s.At[first]=Server.Status(302,"Location: https://github.com"+Repo+"/download/v1.1.0/"+Name("1.1.0")+"\r\n");no("server","redireccion sin fin");Publish(s,"1.1.0",zip);
    using(var x=new CancellationTokenSource()){s.At[file]=Server.Body(zip,-1,0,true,40);Fails("canceled",()=>i.Download(check(),v=>{if(v>.2)x.Cancel();},x.Token),"cancelar a media descarga");Ok(!File.Exists(Path.Combine(i.Work,"download.zip"))&&Tree(i.Root)==before,"cancelada sin rastro");}
    s.At[api]=Server.Status(403);Fails("limited",()=>check(),"limite de GitHub");s.At[api]=Server.Status(500);Fails("server",()=>check(),"error 500");s.At[api]=Server.Body(U("<html>"));Fails("server",()=>check(),"respuesta que no es JSON");s.At[api]=Server.Body(new byte[5<<20]);Fails("badSize",()=>check(),"respuesta enorme");s.At[api]=Server.Status(301,"Location: https://api.github.com/repositories/1/releases\r\n");Fails("notOfficial",()=>check(),"repositorio trasladado");
    Publish(s,"1.1.0",zip);s.At[file]=Server.Body(zip,zip.Length/3,26000);var w=Stopwatch.StartNew();no("offline","servidor que deja de responder");Ok(w.ElapsedMilliseconds<25000,"tiempo de espera limitado "+w.ElapsedMilliseconds);}
   Fails("offline",()=>Catalog.Check(P,SemVersion.Parse("1.0.0"),CancellationToken.None),"sin conexion");}

  public static int Main(string[] a){
   P=Product.Load();if(a.Length>0&&a[0]=="--ironupdater-check"){var h=Path.Combine(Path.GetDirectoryName(Me),"salud.txt");return File.Exists(h)?int.Parse(File.ReadAllText(h)):0;}
   if(a.Length>0&&a[0]=="--duerme"){Thread.Sleep(20000);return 0;}
   if(a.Length>0&&a[0]=="--real"){var ct=CancellationToken.None;var r=Catalog.Check(P,SemVersion.Parse(a[1]),ct);if(r==null){Console.WriteLine("nada nuevo");return 0;}   // solo lectura: lista de publicaciones y manifiesto
    Console.WriteLine(r.Tag+" "+r.Zip.Name+" "+r.Zip.Size+" "+Catalog.ExpectedHash(r,Encoding.UTF8.GetString(Net.Bytes(P,r.Manifest.Url,1<<20,-1,ct))));Console.WriteLine(r.Notes("es").Substring(0,200));return 0;}
   if(a.Length>0&&a[0]=="--paquete"){var i=new Installation(P,a[2]);Console.WriteLine("valido, "+i.Unpack(a[1],SemVersion.Parse(a[3]),x=>{},CancellationToken.None).Count+" archivos");i.Clean();return 0;}
   if(a.Length>0&&(a[0]=="--corta"||a[0]=="--recupera")){var i=new Installation(P,a[1]);i.Step=s=>{if(s==a[3])Process.GetCurrentProcess().Kill();};if(a[0]=="--recupera")i.Recover();else i.Install(i.Unpack(a[2],SemVersion.Parse("1.1.0"),x=>{},CancellationToken.None),SemVersion.Parse("1.1.0"),x=>{});return 0;}
   root=a[0];Directory.CreateDirectory(root);
   foreach(var x in new Dictionary<string,Action>{{"versiones",Versions},{"direcciones",Addresses},{"seleccion",Selection},{"paquetes",Packages},{"instalacion",Install},{"red",Network}}){if(a.Length>1&&!a.Skip(1).Contains(x.Key))continue;int g=good,b=bad;var t=Stopwatch.StartNew();x.Value();Console.WriteLine(x.Key+": "+(good-g)+" bien, "+(bad-b)+" mal, "+t.ElapsedMilliseconds/1000.0+" s");}
   Console.WriteLine("TOTAL "+good+" bien, "+bad+" mal");return bad==0?0:1;}
 }
}
