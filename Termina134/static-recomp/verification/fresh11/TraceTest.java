// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;
import java.io.*;
import java.nio.ByteBuffer;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

public class TraceTest {
    public static void main(String[] args)throws Exception{
        byte[] raw=Files.readAllBytes(Path.of(args[0]));
        ByteBuffer b=ByteBuffer.allocateDirect(FlightReport.LIMIT);
        b.put(raw).flip();
        byte[] shot=Files.readAllBytes(Path.of(args[1]));
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        FlightReport.write(out,b,"fixture",List.of(new FlightReport.Shot(1,2,1,0,shot),
            new FlightReport.Shot(4,5,8,3,null)));
        Map<String,byte[]> entries=new HashMap<>();
        try(ZipInputStream in=new ZipInputStream(new ByteArrayInputStream(out.toByteArray()))){
            for(ZipEntry e;(e=in.getNextEntry())!=null;)entries.put(e.getName(),in.readAllBytes());
        }
        assert entries.keySet().equals(Set.of("game.csv","render.csv","cues.csv","stalls.csv","frames.csv","frames/1.jpg","report.txt"));
        assert Arrays.equals(entries.get("frames/1.jpg"),shot);
        assert new String(entries.get("frames.csv")).lines().count()==3;
        String[] rows=new String(entries.get("game.csv")).split("\n");
        assert rows.length==8193;
        assert rows[2400].split(",")[1].equals("2400");
        assert rows[2401].split(",")[1].equals("10209");
        assert rows[8192].split(",")[1].equals("16000");
        assert rows[8192].split(",")[21].equals("4294967295");
        String renders=new String(entries.get("render.csv"));
        assert renders.lines().count()==24577;
        String[] render=renders.lines().skip(1).findFirst().orElseThrow().split(",");
        assert render.length==36 && render[21].equals("131075");
        assert Arrays.equals(Arrays.copyOfRange(render,28,36),"1,1,1,1,1,9,1,13".split(","));
        assert new String(entries.get("cues.csv")).lines().count()==16385;
        assert new String(entries.get("report.txt")).contains("game rows=8192 dropped=7808");
        System.out.println("PASS native rings to ZIP, 49152 data rows, early and late samples, missing metrics, JPEG and failed image copy");
    }
}
