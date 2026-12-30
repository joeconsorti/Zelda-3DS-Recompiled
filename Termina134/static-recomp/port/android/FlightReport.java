// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.io.*;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

final class FlightReport {
    static final int LIMIT = 8*1024*1024;
    static final String[] NAMES={"game","render","cues","fog"};
    static final String[] COLUMNS={
        "us,frame,audio_tick,gap_us,thread_cpu_us,geometry_us,sound_request_us,sound_update_us,hud_us,queue_us,draws,wing_draws,fairy_requests,dash_requests,source_starts_total,suppressed_total,merged_total,commands_pending,callbacks_total,max_callback_us,max_callback_gap_us,underruns_total,callback_frames,rate_hz,state,minor_faults_total,major_faults_total,preemptions_total",
        "us,frame,interpolated,draws,interpolation_us,setup_us,render_us,thread_cpu_us,previous_gpu_us,pipelines_us,new_pipelines,first_pipeline,terrain_us,fence_us,upload_us,acquire_us,submit_us,present_us,texture_bytes,mesh_bytes,atlas_bytes,flags,minor_faults_total,major_faults_total,preemptions_total,vk_vendor,vk_device,vk_driver,fog_height_pct,fog_tiles,fog_uploaded,fog_pending,fog_overflow,fog_local_mask",
        "us,audio_tick,event,id,slot,detail,source", fogColumns()
    };
    static String fogColumns(){
        StringBuilder header=new StringBuilder("us,frame,interpolated,flags,scene");
        for(int y=0;y<12;y++)for(int x=0;x<16;x++)header.append(",p").append(x).append('_').append(y);
        return header.toString();
    }
    static final class Shot {
        final long start,end;
        final int reason,result;
        final byte[] jpeg;
        Shot(long a,long b,int mask,int status,byte[] data){
            start=a;end=b;reason=mask;result=status;jpeg=data;
        }
    }
    static void text(ZipOutputStream z,String name,String data)throws IOException {
        z.putNextEntry(new ZipEntry(name));
        z.write(data.getBytes(StandardCharsets.UTF_8));
        z.closeEntry();
    }
    static void write(OutputStream stream,ByteBuffer data,String device,List<Shot> shots)throws IOException {
        write(stream,data,device,shots,null,0,"");
    }
    static void write(OutputStream stream,ByteBuffer data,String device,List<Shot> shots,
                      File files,long session,String exits)throws IOException {
        data.order(ByteOrder.LITTLE_ENDIAN);
        long origin=data.getLong();
        try(ZipOutputStream z=new ZipOutputStream(new BufferedOutputStream(stream))){
            z.setLevel(2);
            text(z,"fog-readme.txt","fog.csv records the last 4096 completed submissions on GPUs with fragment storage. Match us to render.csv. Each pX_Y is a 16 by 12 grid sample, top left origin. Zero means no fog shader sample. Otherwise bits 0-7 are opacity / 255, bits 8-30 are ray depth in world units. Compare adjacent rows at similar depth. Empty trace means no GPU samples available.\n");
            if(files!=null)SessionJournal.collect(z,files,session,exits);
            StringBuilder info=new StringBuilder(device);
            StringBuilder events=new StringBuilder("stream,frame,duration_us\n");
            for(int i=0;i<NAMES.length;i++){
                int width=data.getInt(),rows=data.getInt(),dropped=data.getInt(),keep=data.getInt();
                if(width!=COLUMNS[i].split(",").length || rows<0 || rows>data.remaining()/(width*4))
                    throw new IOException("Invalid "+NAMES[i]+" trace");
                info.append("\n").append(NAMES[i]).append(" rows=").append(rows)
                    .append(" dropped=").append(Integer.toUnsignedLong(dropped)).append(" preserved_prefix=").append(keep);
                z.putNextEntry(new ZipEntry(NAMES[i]+".csv"));
                BufferedWriter writer=new BufferedWriter(new OutputStreamWriter(z,StandardCharsets.UTF_8));
                writer.write(COLUMNS[i]);
                if(i==1)writer.write(",fog_actor,fog_grounded,fog_terrain,fog_advanced,fog_step,fog_cover,fog_bound,fog_wake");
                writer.write('\n');
                StringBuilder row=new StringBuilder(240);
                for(int n=0;n<rows;n++){
                    if(i<2){
                        int at=data.position();
                        long duration=Integer.toUnsignedLong(data.getInt(at+(i==0?12:24)));
                        if(duration>=100000)events.append(NAMES[i]).append(',').append(Integer.toUnsignedLong(data.getInt(at+4))).append(',').append(duration).append('\n');
                    }
                    row.setLength(0);
                    int fog=i==1?data.getInt(data.position()+21*4)>>>18:0;
                    for(int j=0;j<width;j++){
                        if(j!=0)row.append(',');
                        int value=data.getInt();
                        row.append(Integer.toUnsignedLong(i==1 && j==21?value&0x3ffff:value));
                    }
                    if(i==1){
                        for(int bit=0;bit<5;++bit)row.append(',').append((fog>>>bit)&1);
                        row.append(',').append((fog>>>5)&15).append(',').append((fog>>>9)&1).append(',').append(fog>>>10);
                    }
                    writer.write(row.toString());writer.write('\n');
                }
                writer.flush();z.closeEntry();
            }
            text(z,"stalls.csv",events.toString());
            info.append("\nstalls.csv lists retained game gaps and render durations of at least 100 ms.");
            if(data.hasRemaining())throw new IOException("Unexpected trace payload");
            StringBuilder index=new StringBuilder("file,request_us,copy_complete_us,reason_mask,copy_status\n");
            int n=0;
            for(Shot s:shots){
                if(s.jpeg!=null){
                    String name="frames/"+(++n)+".jpg";
                    z.putNextEntry(new ZipEntry(name));z.write(s.jpeg);z.closeEntry();
                    index.append(name);
                }
                index.append(',').append(s.start-origin).append(',').append(s.end-origin)
                    .append(',').append(s.reason).append(',').append(s.result).append('\n');
            }
            text(z,"frames.csv",index.toString());
            text(z,"report.txt",info+"\nGame and render share the source frame number. Times use session microseconds modulo 2^32. GPU timing belongs to the preceding submission. Zero GPU time or 4294967295 underruns means unavailable.\n"+
                "State bits 0..3 are gameplay, panel, startup queue and reminder. Page starts at bit 8. Render bits 0..2 are success, presented and copy mode. Features start at bit 8.\n"+
                "Fog columns track player pose, ground contact, eligible scene, simulation tick, step input, local terrain coverage (0..15), shader enabled and wake amplitude (0..15). fog_cells counts eligible cells per terrain level by grid spacing in world units. Read counts on fog_advanced rows and compare interpolated frames with originals. Coverage and amplitude are sampled on simulation ticks before depth testing.\n"+
                "Cue events 0 request, 1 source, 2 refresh, 3 blocked, 4 merged, 5 started, 6 failed, 7 initial gain, 8 completed, 9 stopped, 10 released before start, 11 replaced. Detail holds policy for 1/2, matched slot for 3, playCue duration in us for 5/6, source gain times 1000 for 7-9, replacement cue for 11. Slot 4294967295 means unspecified.\n"+
                "Image triggers 1 dash, 2 fairy cue, 4 game gap, 8 slow render, 16 wings, 32 follow-up, 64 export. Surface copies are asynchronous. No microphone or game files included.\n");
        }
    }
}
