package org.saria.termina;
import java.io.*;
import java.util.*;
import java.util.zip.*;
import java.nio.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
public class Reports {
 public static void main(String[] args)throws Exception {
  File files=new File(args[1]);
  if(args[0].equals("abort")){
   SessionJournal j=new SessionJournal(files,1234567890001L);
   long[] v=new long[29];
   for(int i=0;i<85;i++){
    v[0]=i*30;
    j.sample(1234567890001L+1000L*i,v);
   }
   j.exception(new IllegalStateException("omit private message"));
   Runtime.getRuntime().halt(73);
  }
  SessionJournal next=new SessionJournal(files,1234567890002L);
  for(String id:List.of("1234567890001.cpu","1234567890002.cpu"))Files.copy(new File(args[2],id).toPath(),new File(next.dir,id).toPath());
  next.append("GAME_STOP Status 5, PC 00622ea4");
  Files.write(new File(next.dir,next.id+".cpu").toPath(),new byte[11],StandardOpenOption.APPEND);
  ByteBuffer b=ByteBuffer.allocate(2048).order(ByteOrder.LITTLE_ENDIAN);
  b.putLong(1);
  for(String col:FlightReport.COLUMNS)b.putInt(col.split(",").length).putInt(0).putInt(0).putInt(0);
  b.flip();
  File out=new File(files,"all.zip");
  try(FileOutputStream stream=new FileOutputStream(out)){
   FlightReport.write(stream,b,"device",List.of(),files,next.id,"example OS exit");
  }
  try(ZipFile z=new ZipFile(out)){
   String csv=new String(z.getInputStream(z.getEntry("fallbacks.csv")).readAllBytes(),StandardCharsets.UTF_8);
   String stops=new String(z.getInputStream(z.getEntry("crashes.txt")).readAllBytes(),StandardCharsets.UTF_8);
   String[] ring=new String(z.getInputStream(z.getEntry("recent.csv")).readAllBytes(),StandardCharsets.UTF_8).split("\n");
   assert ring.length==61 && ring[1].split(",")[2].equals("750") && ring[60].split(",")[2].equals("2520");
   assert ring[0].split(",").length==ring[60].split(",").length;
   System.out.println(csv);
   assert csv.contains("thumb,001003c1,00622ea4,00622ea8,3,resumed,0,32,2002 3001 4770");
   assert csv.contains("1,thumb,001003cd,00622ea4,00622ea8,0,declined,6,1,6000");
   assert csv.contains("utf16,001003f9,00622ea4,00622ea8,5,resumed,0,1,6901 1c8a 6102 8808 4770");
   assert csv.contains("2,resumed,0,1,e2844001 e2844001");
   assert stops.contains("INTERRUPTED")&&stops.contains("ACTIVE")&&stops.contains("GAME_STOP Status 5");
   assert stops.contains("IllegalStateException")&&!stops.contains("omit private message")&&stops.contains("Incomplete journal");
   assert z.getEntry("report.txt")!=null && z.getEntry("game.csv")!=null && z.getEntry("stalls.csv")!=null;
  }
  b.rewind();
  next.cacheStop(b,"example stop");next.end();
  File launcher=new File(files,"launcher.zip");
  try(ZipOutputStream stream=new ZipOutputStream(new FileOutputStream(launcher))){
   SessionJournal.collect(stream,files,0,"system");
  }
  try(ZipFile z=new ZipFile(launcher)){
   assert z.getEntry("last-stop/game.csv")!=null && z.getEntry("last-stop/stalls.csv")!=null;
   assert z.getEntry("fallbacks.csv")!=null && z.getEntry("last-stop/fallbacks.csv")==null;
   assert new String(z.getInputStream(z.getEntry("last-stop/report.txt")).readAllBytes()).contains("example stop");
  }
  for(long i=3;i<=18;i++)new SessionJournal(files,1234567890000L+i).end();
  assert next.dir.list().length==16;
  for(int w=96;w<=1600;w++)for(double ratio:new double[]{7.8,8.4,10,14}){
   final int width=w,h=w/4;
   int size=TitleFit.fit(w,h,x->ratio*x<=.94*width && x*1.3<=.90*h);
   assert ratio*size<=width*.94 && size*1.3<=.90*h;
  }
  System.out.println("PASS process exit, crash history, native fallback ZIP, truncated tail, rotation, title fit");
 }
}
