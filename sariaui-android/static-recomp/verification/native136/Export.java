// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;
import java.io.*;
import java.util.zip.*;
import java.nio.file.*;
public class Export {
    public static void main(String[] args)throws Exception{
        File root=new File(args[0]);
        File report=new File(root,"report.zip");
        try(ZipOutputStream z=new ZipOutputStream(new FileOutputStream(report))){
            SessionJournal.collect(z,root,0,"restart");
        }
        try(ZipFile z=new ZipFile(report)){
            String a=new String(z.getInputStream(z.getEntry("fallbacks.csv")).readAllBytes());
            assert a.contains("arm,00100008,00100000,00100004,3,resumed,0,7,e3a00008 e2800003 e12fff1e"):a;
            assert a.contains("arm-interpreter,00100008,00100000,00100004,3,resumed,0,1"):a;
            assert a.contains("arm,ffff0000,00100000,00100004,0,declined,6,1,unavailable"):a;
            assert new String(z.getInputStream(z.getEntry("crashes.txt")).readAllBytes()).contains("INTERRUPTED");
            System.out.println("PASS crash restart export of native addresses, instructions, count and declines");
        }
        SessionJournal next=new SessionJournal(root,1234567890124L);
        java.nio.ByteBuffer trace=java.nio.ByteBuffer.wrap(Files.readAllBytes(root.toPath().resolve("trace")));
        for(int i=0;i<75;i++)next.sample(10000+i,new long[29]);
        next.cacheStop(trace,"Vulkan stop");
        next.end();
        trace.rewind();
        File live=new File(root,"live.zip");
        FlightReport.write(new FileOutputStream(live),trace,"test",java.util.List.of(),root,0,"exits");
        try(ZipFile z=new ZipFile(live)){
            for(String prefix:new String[]{"","last-stop/"}){
                String stalls=new String(z.getInputStream(z.getEntry(prefix+"stalls.csv")).readAllBytes());
                assert stalls.contains("game,81,140000") && stalls.contains("render,81,175000"):stalls;
                assert z.getEntry(prefix+"cues.csv")!=null;
            }
            String ring=new String(z.getInputStream(z.getEntry("recent.csv")).readAllBytes());
            assert ring.lines().count()==61:ring;
            assert z.getEntry("fallbacks.csv")!=null;
        }
        for(int i=0;i<17;i++)new SessionJournal(root,1234567890200L+i).end();
        assert next.dir.list().length==16;
        System.out.println("PASS native trace, launcher stop cache, consolidated ZIP, sample rotation, retention");
    }
}
