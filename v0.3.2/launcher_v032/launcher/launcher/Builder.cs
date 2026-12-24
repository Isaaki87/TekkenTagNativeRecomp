// SPDX-License-Identifier: GPL-3.0-or-later
// The engine is distributed without anything derived from the game. This class completes it on the user's computer, from the user's own disc image,
// by running builder\genera.py (bundled Python and clang) and accepts the result only if its SHA-256 is the certified one.
using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace PunoLauncher {
 public sealed class EngineMissing : Exception { public EngineMissing():base("The game engine has not been built on this computer yet."){} }
 public sealed class RuntimeMissing : Exception { public RuntimeMissing():base("Microsoft Visual C++ Redistributable (x64) 14.40 or later is required."){} }
 public static class Builder {
  public const string RuntimeUrl="https://aka.ms/vs/17/release/vc_redist.x64.exe";   // official Microsoft address
  static readonly string[] Runtime={"msvcp140.dll","msvcp140_atomic_wait.dll","vcruntime140.dll","vcruntime140_1.dll"};
  public static bool RuntimeReady(string system){try{return Runtime.All(f=>File.Exists(Path.Combine(system,f)))&&new Version(FileVersionInfo.GetVersionInfo(Path.Combine(system,Runtime[0])).FileMajorPart,FileVersionInfo.GetVersionInfo(Path.Combine(system,Runtime[0])).FileMinorPart)>=new Version(14,40);}catch{return false;}}
  public static void NeedRuntime(){if(!RuntimeReady(Environment.SystemDirectory))throw new RuntimeMissing();}
  public static bool Ready(EngineInfo e,string bin,string exe){string want;if(e.Built==null||!e.Built.TryGetValue(exe,out want))throw new InvalidDataException("Unknown engine.");var p=Files.Child(bin,exe);return File.Exists(p)&&Files.Hash(p)==want;}
  // Work folder: inside the data folder; if that path is long, in the user's temporary folder (Windows limits paths to 260 characters).
  static string Work(string root){return root.Length<=100?Path.Combine(root,"engine-build"):Path.Combine(Path.GetTempPath(),"TTNR-engine-build");}
  public static void Build(Store store,string workspace,EngineInfo e,string exe,string iso,Action<int> progress,CancellationToken ct){
   NeedRuntime();var tools=Path.Combine(workspace,"builder");var python=Path.Combine(tools,"python","python.exe");var script=Path.Combine(tools,"genera.py");var bin=Files.Child(workspace,e.Hint);
   if(!File.Exists(python)||!File.Exists(script))throw new FileNotFoundException("The builder folder is missing. Extract the whole package again.");
   var work=Work(store.Root);Files.NoLinks(Path.GetDirectoryName(work));if(new DriveInfo(Path.GetPathRoot(work)).AvailableFreeSpace<400L*1024*1024)throw new IOException("At least 400 MB of free space are required to build the engine.");
   Wipe(work);var log=new StringBuilder();int code=-1;store.Event("preparation","engine_started");
   try{
    var args=new[]{"-I",script,"--iso",Path.GetFullPath(iso),"--work",work,"--engine",exe.Contains("sse41")?"sse41":"avx2","--out",Path.Combine(bin,exe)};
    var p=new ProcessStartInfo(python,String.Join(" ",args.Select(Service.Quote))){UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true,WorkingDirectory=tools};
    foreach(var k in p.EnvironmentVariables.Keys.Cast<string>().Where(k=>k.StartsWith("PYTHON",StringComparison.OrdinalIgnoreCase)||new[]{"CPATH","C_INCLUDE_PATH","CPLUS_INCLUDE_PATH","CCC_OVERRIDE_OPTIONS","CLANG_CONFIG_FILE_SYSTEM_DIR","CLANG_CONFIG_FILE_USER_DIR"}.Contains(k.ToUpperInvariant())).ToArray())p.EnvironmentVariables.Remove(k);
    using(var job=new Job())using(var q=new Process{StartInfo=p}){
     q.OutputDataReceived+=(s,x)=>{if(x.Data==null)return;int n;var f=x.Data.Split(' ');if(f.Length>1&&f[0]=="PROGRESS"&&int.TryParse(f[1],out n)){if(progress!=null)progress(n);}else lock(log)log.AppendLine(x.Data);};
     q.ErrorDataReceived+=(s,x)=>{if(x.Data!=null)lock(log)log.AppendLine(x.Data);};
     q.Start();job.Add(q);try{q.PriorityClass=ProcessPriorityClass.BelowNormal;}catch(InvalidOperationException){}q.BeginOutputReadLine();q.BeginErrorReadLine();
     while(!q.WaitForExit(150))if(ct.IsCancellationRequested){job.Kill();q.WaitForExit(10000);ct.ThrowIfCancellationRequested();}
     q.WaitForExit();code=q.ExitCode;}
    if(code!=0||!Ready(e,bin,exe))throw new IOException("The engine could not be built (code "+code+"). See PrivateGameLogs\\engine-build.log.");
    store.Event("preparation","engine_ready");
   }finally{
    if(log.Length>0)try{var d=Path.Combine(store.Root,"PrivateGameLogs");Directory.CreateDirectory(d);File.WriteAllText(Path.Combine(d,"engine-build.log"),log.ToString());}catch(IOException){}
    Wipe(work);try{File.Delete(Path.Combine(bin,exe+".new"));}catch(IOException){}catch(UnauthorizedAccessException){}
   }
  }
  // Only this program's own work folder, which has a fixed name.
  static void Wipe(string work){for(int i=0;i<20&&Directory.Exists(work);i++)try{Directory.Delete(work,true);}catch(IOException){Thread.Sleep(100);}catch(UnauthorizedAccessException){Thread.Sleep(100);}}
  // Python and its compilers end together: on cancel, or if the launcher is closed.
  sealed class Job:IDisposable{
   [StructLayout(LayoutKind.Sequential)]struct Basic{public long a,b;public uint flags;public UIntPtr c,d;public uint e;public UIntPtr f;public uint g,h;}
   [StructLayout(LayoutKind.Sequential)]struct Extended{public Basic basic;public ulong r1,r2,r3,r4,r5,r6;public UIntPtr m1,m2,m3,m4;}
   [DllImport("kernel32.dll",CharSet=CharSet.Unicode)]static extern IntPtr CreateJobObject(IntPtr a,string n);
   [DllImport("kernel32.dll")]static extern bool SetInformationJobObject(IntPtr j,int c,ref Extended i,uint n);
   [DllImport("kernel32.dll")]static extern bool AssignProcessToJobObject(IntPtr j,IntPtr p);
   [DllImport("kernel32.dll")]static extern bool TerminateJobObject(IntPtr j,uint c);
   [DllImport("kernel32.dll")]static extern bool CloseHandle(IntPtr h);
   IntPtr h=CreateJobObject(IntPtr.Zero,null);
   public Job(){var x=new Extended();x.basic.flags=0x2000;SetInformationJobObject(h,9,ref x,(uint)Marshal.SizeOf(typeof(Extended)));}
   public void Add(Process p){AssignProcessToJobObject(h,p.Handle);}public void Kill(){TerminateJobObject(h,1);}public void Dispose(){CloseHandle(h);}
  }
 }
}
