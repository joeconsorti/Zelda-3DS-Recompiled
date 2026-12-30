// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.zip.*;

// No Android dependencies so recovery can also be exercised after an abrupt JVM exit.
final class SessionJournal {
    private static final int KEEP=16;
    private static final String GUIDE=
        "fallbacks.csv groups CPU recovery attempts by session, path, entry, caller, link register and result.\n"+
        "Targets, call sites, link registers and opcodes are hexadecimal. Thumb targets retain bit 0.\n"+
        "Status 0 means resumed. 1 invalid input, 2 memory fault, 4 budget limit, 6 missing target, 10 unsupported.\n"+
        "A declined attempt can have no readable instruction. Hits are cumulative, not per-frame.\n"+
        "recent.csv contains up to 60 samples per session. Timings are peaks in microseconds.\n"+
        "crashes.txt includes controlled stops, Java exception frames, session markers and available Android exit reasons.\n"+
        "last-stop/ is the latest retained controlled stop. A hard process kill may leave only partial evidence.\n";
    final File dir;
    final long id;
    private boolean ended;
    private int next;
    private static final int SAMPLES=60;
    private static final int[] INDEX={0,1,2,3,5,6,7,8,9,10,11,19,20,21,22,23,24,25,26,27,28};
    private static final int BYTES=8*(1+INDEX.length);
    // Sample the counters already used by the HUD. No extra GPU readback.
    synchronized void sample(long timestamp,long[] counters){
        if(ended || counters.length<29)return;
        ByteBuffer buffer=ByteBuffer.allocate(BYTES);
        buffer.putLong(timestamp);
        for(int i:INDEX)buffer.putLong(counters[i]);
        try(RandomAccessFile log=new RandomAccessFile(new File(dir,id+".ring"),"rw")){
            log.seek((long)next*BYTES);
            log.write(buffer.array());
            next=(next+1)%SAMPLES;
        }catch(IOException ignored){}
    }
    private static void samples(ZipOutputStream z,File dir,File[] sessions)throws IOException{
        z.putNextEntry(new ZipEntry("recent.csv"));
        Writer out=new BufferedWriter(new OutputStreamWriter(z,StandardCharsets.UTF_8));
        out.write("session_ms,time_ms,frame,output,interpolated,vulkan_step,fallback_slots,game_cpu_us,render_cpu_us,gpu_us,audio_us,underruns,gap_us,mesh,ui,sprite,audio,pipeline_draws,last_draw_pc_decimal,last_cue_decimal,recovered_reads,backup_errors,journal_errors\n");
        for(File session:sessions){
            String id=stem(session);
            File ring=new File(dir,id+".ring");
            if(!ring.isFile())continue;
            List<ByteBuffer> rows=new ArrayList<>();
            try(DataInputStream input=new DataInputStream(new BufferedInputStream(new FileInputStream(ring)))){
                long count=Math.min(SAMPLES,ring.length()/BYTES);
                for(int i=0;i<count;i++){
                    byte[] bytes=new byte[BYTES];
                    input.readFully(bytes);
                    rows.add(ByteBuffer.wrap(bytes));
                }
            }catch(IOException ignored){continue;}
            rows.sort(Comparator.comparingLong(b->b.getLong(0)));
            for(ByteBuffer b:rows){
                out.write(id);
                while(b.hasRemaining())out.write(","+b.getLong());
                out.write('\n');
            }
        }
        out.flush();z.closeEntry();
    }
    SessionJournal(File files,long start){
        dir=new File(files,"mm-reports");
        dir.mkdirs();
        long unique=start;
        while(new File(dir,unique+".events").exists() || new File(dir,unique+".cpu").exists())unique++;
        id=unique;
        append("START");
        File[] sessions=list(dir);
        for(int i=KEEP;i<sessions.length;i++){
            File old=sessions[i];
            new File(dir,stem(old)+".cpu").delete();
            new File(dir,stem(old)+".ring").delete();
            new File(dir,stem(old)+".stop").delete();
            new File(dir,stem(old)+".render").delete();
            new File(dir,stem(old)+".render.tmp").delete();
            new File(dir,stem(old)+".part").delete();
            old.delete();
        }
    }
    private static File[] list(File dir){
        File[] a=dir.listFiles((folder,name)->name.matches("[0-9]{13,19}\\.events"));
        if(a==null)return new File[0];
        Arrays.sort(a,Collections.reverseOrder());
        return a;
    }
    private static String stem(File f){return f.getName().split("\\.")[0];}
    synchronized void append(String event){
        try(FileOutputStream out=new FileOutputStream(new File(dir,id+".events"),true)){
            out.write((System.currentTimeMillis()+" "+event+"\n").getBytes(StandardCharsets.UTF_8));
        }catch(IOException ignored){}
    }
    synchronized void end(){
        if(!ended){append("END");ended=true;}
    }
    void exception(Throwable error){
        StringBuilder message=new StringBuilder("JAVA_EXCEPTION ");
        for(int n=0;n<4 && error!=null;n++,error=error.getCause()){
            message.append(error.getClass().getName()).append('\n');
            StackTraceElement[] frames=error.getStackTrace();
            for(int i=0;i<Math.min(32,frames.length);i++)message.append("  ").append(frames[i]).append('\n');
        }
        append(message.toString());
    }
    // Retain the latest controlled stop even if the player leaves the dialog.
    // Never include the history inside this cache or recursively nest archives.
    void cacheStop(ByteBuffer trace,String details)throws IOException{
        File scratch=new File(dir,id+".part");
        File complete=new File(dir,id+".stop");
        try {
            try(FileOutputStream out=new FileOutputStream(scratch)){
                FlightReport.write(out,trace,"Session "+id+" "+details,Collections.emptyList());
            }
            if(!scratch.renameTo(complete))throw new IOException("Stop cache commit failed");
            for(File old:list(dir)){
                String prefix=stem(old);
                if(prefix.compareTo(Long.toString(id))<0)new File(dir,prefix+".stop").delete();
            }
        }finally{scratch.delete();}
    }
    private static void includeStop(ZipOutputStream z,File dir,File[] sessions,long active,StringBuilder events)throws IOException{
        for(File session:sessions){
            String id=stem(session);
            File stop=new File(dir,id+".stop");
            if(!stop.isFile() || Long.toString(active).equals(id))continue;
            ZipFile cache;
            try{cache=new ZipFile(stop);}
            catch(IOException e){events.append("Previous stop cache unavailable\n");continue;}
            try(ZipFile archive=cache){
                for(String name:new String[]{"game.csv","render.csv","cues.csv","stalls.csv","report.txt"}){
                    ZipEntry entry=archive.getEntry(name);
                    if(entry==null || entry.getSize()<0 || entry.getSize()>16777216)continue;
                    z.putNextEntry(new ZipEntry("last-stop/"+name));
                    try(InputStream input=archive.getInputStream(entry)){
                        byte[] buf=new byte[16384];
                        for(;;){
                            int n;
                            try{n=input.read(buf);}catch(IOException error){
                                events.append("Incomplete previous stop: ").append(name).append('\n');break;
                            }
                            if(n<0)break;
                            z.write(buf,0,n);
                        }
                    }
                    z.closeEntry();
                }
            }
            events.append("last-stop/ contains session ").append(id).append('\n');
            return;
        }
    }
    volatile String pendingRender;
    private String lastRender;
    synchronized void flushRender(){
        String rows=pendingRender;
        if(rows==null || rows.equals(lastRender))return;
        File temp=new File(dir,id+".render.tmp");
        try{
            try(FileOutputStream stream=new FileOutputStream(temp)){
                stream.write(rows.getBytes(StandardCharsets.UTF_8));
            }
            if(temp.renameTo(new File(dir,id+".render")))lastRender=rows;
        }catch(IOException ignored){temp.delete();}
    }
    private static void renderTables(ZipOutputStream z,File dir,File[] sessions,long active)throws IOException{
        String[] names={"render_failures","missing_materials","missing_textures","particle_failures","runtime_recoveries"};
        List<String> types=Arrays.asList("draw","material","texture","particle","recovered","overflow");
        StringBuilder[] tables=new StringBuilder[names.length];
        for(int i=0;i<tables.length;i++)tables[i]=new StringBuilder(
                "session_ms,category,reason,first_frame,last_frame,scene,room,pc_hex,resource_hex,detail_hex,status,hits\n");
        StringBuilder summary=new StringBuilder("Current session "+active+"\n"+
            "Counts are observations. A failed driver attempt can also appear as recovered.\n"+
            "Scene and player room are -1 when unavailable. GPU events use presentation frames.\n"+
            "Sprite submissions include possible particles. Unsubmitted effects cannot be detected.\n"+
            "Resource and detail are guest IDs, addresses, dimensions or pipeline IDs. Status is call-specific.\n"+
            "CPU recovery attempts and outcomes are in fallbacks.csv.\n");
        for(File f:sessions){
            String id=stem(f);
            File file=new File(dir,id+".render");
            if(!file.isFile() || file.length()>65536)continue;
            long[] totals=new long[types.size()];
            try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(file),StandardCharsets.UTF_8))){
                for(String row;(row=in.readLine())!=null;){
                    String[] fields=row.split(",",-1);
                    if(fields.length!=11)continue;
                    int kind=types.indexOf(fields[0]);
                    if(kind<0)continue;
                    try{totals[kind]+=Long.parseLong(fields[10]);}
                    catch(NumberFormatException malformed){continue;}
                    tables[kind==5?0:kind].append(id).append(',').append(row).append('\n');
                }
            }
            summary.append(id);
            for(int i=0;i<totals.length;i++)summary.append("  ").append(types.get(i)).append('=').append(totals[i]);
            summary.append('\n');
        }
        for(int i=0;i<names.length;i++)FlightReport.text(z,names[i]+".csv",tables[i].toString());
        FlightReport.text(z,"session_summary.txt",summary.toString());
    }
    static void collect(ZipOutputStream z,File files,long active,String systemExits)throws IOException{
        File dir=new File(files,"mm-reports");
        File[] sessions=list(dir);
        FlightReport.text(z,"diagnostics.txt",GUIDE);
        renderTables(z,dir,sessions,active);
        samples(z,dir,sessions);
        StringBuilder events=new StringBuilder("Timestamps are Unix milliseconds. An interrupted session can also be an OS kill or force stop.\n");
        StringBuilder audio=new StringBuilder("Playback in seconds. Sustained effects at 8s and every 30s may include intentional loops. End times are sampled.\n");
        z.putNextEntry(new ZipEntry("fallbacks.csv"));
        Writer csv=new BufferedWriter(new OutputStreamWriter(z,StandardCharsets.UTF_8));
        csv.write("session_ms,kind,target,call_site,link_register,executed_slots,outcome,status,hits,opcodes_hex\n");
        for(File f:sessions){
            String id=stem(f);
            events.append("\nSession ").append(id).append('\n');
            boolean clean=false;
            try(BufferedReader in=new BufferedReader(new InputStreamReader(new FileInputStream(f),StandardCharsets.UTF_8))){
                for(String line;(line=in.readLine())!=null;){
                    clean|=line.endsWith(" END");
                    if(line.contains(" AUDIO_WATCH "))audio.append(id).append(" ").append(line).append('\n');
                    events.append(line).append('\n');
                }
            }catch(IOException e){events.append("Session marker unavailable\n");}
            if(!clean)events.append(id.equals(Long.toString(active))?"ACTIVE\n":"INTERRUPTED (no clean end marker)\n");
            File entries=new File(dir,id+".cpu");
            if(!entries.isFile()){events.append("No CPU journal opened\n");continue;}
            try(DataInputStream in=new DataInputStream(new BufferedInputStream(new FileInputStream(entries)))){
                long length=entries.length();
                if(length%128!=0)events.append("Incomplete journal tail ignored\n");
                byte[] block=new byte[128];
                ByteBuffer b=ByteBuffer.wrap(block).order(ByteOrder.LITTLE_ENDIAN);
                for(long n=0;n<length/128;n++){
                    in.readFully(block);b.rewind();
                    int mode=b.getInt(),kind=mode&0x7fffffff;
                    int target=b.getInt(),site=b.getInt(),lr=b.getInt(),slots=b.getInt(),status=b.getInt();
                    long hits=b.getLong();
                    if(kind<1||kind>3||slots<0||slots>24||hits<=0){
                        events.append("Invalid journal row ").append(n).append('\n');continue;
                    }
                    String label=kind==1?"arm":kind==2?"thumb":"utf16";
                    csv.write(String.format(Locale.ROOT,"%s,%s,%08x,%08x,%08x,%d,%s,%d,%d,",
                        id,label,target,site,lr,slots,status==0?"resumed":"declined",status,hits));
                    if(mode<0)csv.write("unavailable");
                    else for(int j=0;j<Math.max(1,slots);j++){
                        if(j!=0)csv.write(' ');
                        csv.write(String.format(Locale.ROOT,kind==1?"%08x":"%04x",b.getInt()));
                    }
                    csv.write('\n');
                }
            }
        }
        csv.flush();z.closeEntry();
        FlightReport.text(z,"audio-watch.txt",audio.toString());
        includeStop(z,dir,sessions,active,events);
        FlightReport.text(z,"crashes.txt",events.append("\nAndroid process exits\n").append(systemExits).toString());
    }
}
