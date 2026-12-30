package org.saria.termina;
import java.io.*;
import java.nio.*;
import java.util.*;
import java.util.zip.*;
public class CheckReport {
 public static void main(String[] args)throws Exception {
  ByteBuffer b=ByteBuffer.allocate(2048).order(ByteOrder.LITTLE_ENDIAN);
  b.putLong(1);
  for(int i=0;i<3;i++){
   int w=FlightReport.COLUMNS[i].split(",").length;
   b.putInt(w).putInt(1).putInt(0).putInt(1);
   for(int j=0;j<w;j++)b.putInt(j==1?8879:j==(i==0?3:6)?100000:0);
  }
  b.flip();
  ByteArrayOutputStream out=new ByteArrayOutputStream();
  FlightReport.write(out,b,"Target 001003f9",List.of());
  ZipInputStream in=new ZipInputStream(new ByteArrayInputStream(out.toByteArray()));
  Map<String,String> files=new HashMap<>();
  for(ZipEntry e;(e=in.getNextEntry())!=null;)files.put(e.getName(),new String(in.readAllBytes()));
  if(!files.get("report.txt").contains("Target 001003f9")||!files.get("stalls.csv").equals("stream,frame,duration_us\ngame,8879,100000\nrender,8879,100000\n"))throw new AssertionError();
  System.out.println("PASS report "+files.keySet());
 }
}
