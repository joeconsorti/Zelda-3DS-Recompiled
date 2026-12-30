"""Check Android-specific forwarding and exit classification with test doubles."""
from pathlib import Path
import os,sys,subprocess
root=Path(sys.argv[1])
root.mkdir(exist_ok=True)
sources={
"android/os/Build.java":"""package android.os;
public class Build {public static class VERSION {public static int SDK_INT=35;} }""",
"android/content/Context.java":"""package android.content;
public class Context {
 public static final int MODE_PRIVATE=0;
 public java.io.File getFilesDir(){return new java.io.File(System.getProperty("test.files"));}
 public String getPackageName(){return "org.saria.termina";}
 public <T> T getSystemService(Class<T> cls){return cls.cast(new android.app.ActivityManager());}
 public Preferences getSharedPreferences(String name,int mode){return new Preferences();}
 public static class Preferences {public String getString(String k,String d){return "persisted summary";}}
}""",
"android/app/Application.java":"""package android.app;
public class Application extends android.content.Context {public void onCreate(){} }""",
"android/app/ActivityManager.java":"""package android.app;
public class ActivityManager {
 public java.util.List<ApplicationExitInfo> getHistoricalProcessExitReasons(String name,int pid,int count){
  assert name.equals("org.saria.termina") && pid==0 && count==32;
  return java.util.List.of(new ApplicationExitInfo(5),new ApplicationExitInfo(6),new ApplicationExitInfo(10));
 }
}""",
"android/app/ApplicationExitInfo.java":"""package android.app;
public class ApplicationExitInfo {
 public static final int REASON_CRASH_NATIVE=5,REASON_ANR=6,REASON_CRASH=4,REASON_LOW_MEMORY=3,REASON_SIGNALED=2,REASON_USER_REQUESTED=10;
 final int reason;
 public ApplicationExitInfo(int r){reason=r;}
 public int getReason(){return reason;}
 public int getStatus(){return 11;}
 public int getPid(){return 155;}
 public long getTimestamp(){return 1700000000415L;}
 public long getPss(){return 2000L;}
}""",
"org/saria/termina/Check.java":"""package org.saria.termina;
import java.io.*;
import java.util.zip.*;
public class Check {
 public static void main(String[] args)throws Exception{
  CrashReports app=new CrashReports();
  if(args.length>0){
   Thread.setDefaultUncaughtExceptionHandler((t,e)->Runtime.getRuntime().halt(74));
   app.onCreate();CrashReports.begin(app);
   throw new IllegalArgumentException("do not share");
  }
  File f=new File(app.getFilesDir(),"test.zip");
  try(FileOutputStream out=new FileOutputStream(f)){CrashReports.history(app,out);}
  try(ZipFile z=new ZipFile(f)){
   String info=new String(z.getInputStream(z.getEntry("crashes.txt")).readAllBytes());
   assert info.contains("IllegalArgumentException") && !info.contains("do not share");
   assert info.contains("Check.main") && info.contains("INTERRUPTED");
   assert info.contains("native crash reason=5 status=11") && info.contains("ANR") && info.contains("user requested");
   assert new String(z.getInputStream(z.getEntry("report.txt")).readAllBytes()).contains("persisted summary");
   assert z.getEntry("recent.csv")!=null && z.getEntry("fallbacks.csv")!=null;
  }
  android.os.Build.VERSION.SDK_INT=28;
  assert CrashReports.exits(app).contains("Android 11");
  System.out.println("PASS uncaught Java handler, delegation, process restart, simulated Android exit reasons and launcher ZIP");
 }
}"""
}
for name,src in sources.items():
    path=root/name
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(src)
subprocess.run([os.environ['JAVAC'],'-d',root,*[root/name for name in sources],
    *[Path('port/android')/(n+'.java') for n in ('CrashReports','SessionJournal','FlightReport')]],check=True)
cmd=['java','-ea','-Dtest.files='+str(root),'-cp',root,'org.saria.termina.Check']
assert subprocess.run(cmd+['die']).returncode==74
subprocess.run(cmd,check=True)
