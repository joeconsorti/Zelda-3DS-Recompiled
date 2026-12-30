package org.saria.termina;
public class CheckLog {
 public static void main(String[] args){
  long[] v=new long[28];
  String history="";
  for(int i=0;i<32;i++){
   RecoveryLog log=new RecoveryLog(history,i);
   assert log.update(0,v,null,false)!=null;
   v[19]++;
   assert log.update(50,v,null,false)==null;
   assert log.update(11000,v,null,false)!=null;
   assert log.update(22000,v,null,false)==null;
   history=log.update(23000,v,"status 5\nTarget 001003f9",true);
   assert history.split("\\n").length<=16;
  }
  assert history.startsWith("Fresh 15 session 31 ") && history.contains("mesh=32") && history.contains("Target 001003f9");
  System.out.println("PASS deduplication, update limit, stop and history rotation");
 }
}
