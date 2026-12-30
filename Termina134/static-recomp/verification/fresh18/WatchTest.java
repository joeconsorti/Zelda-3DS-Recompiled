package org.saria.termina;
import java.util.zip.*;
import java.io.*;
import java.nio.file.*;
public class WatchTest {
 public static void main(String[] args)throws Exception{
    File root=Files.createTempDirectory("audioWatch").toFile();
    SessionJournal j=new SessionJournal(root,System.currentTimeMillis());
    AudioWatch w=new AudioWatch();
    long[] v=new long[AudioWatch.FIRST+64];
    long key=(0x07eaL<<32)|0xfa000004L;
    v[31]=key|(7L<<48);
    assert w.sample(v)==null;
    v[31]=key|(8L<<48);
    String first=w.sample(v);
    assert first.contains("sustained") && first.contains("010007ea");
    j.append(first);
    assert w.sample(v)==null;
    v[31]=key|(30L<<48);j.append(w.sample(v));
    v[31]=0;j.append(w.sample(v));
    j.end();
    new SessionJournal(root,j.id+1);
    File saved=new File(root,"report.zip");
    try(ZipOutputStream z=new ZipOutputStream(new FileOutputStream(saved))){
        SessionJournal.collect(z,root,j.id+1,"");
    }
    try(ZipFile z=new ZipFile(saved)){
        String text=new String(z.getInputStream(z.getEntry("audio-watch.txt")).readAllBytes());
        assert text.contains("seconds=8") && text.contains("seconds=30") && text.contains("ended") && text.contains("owner=fa000004");
        System.out.println(text);
    }
 }
}
