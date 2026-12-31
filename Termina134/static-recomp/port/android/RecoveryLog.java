// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.util.Locale;

// Keep each session's latest cumulative totals, never a per-frame disk log.
final class RecoveryLog {
    static final String BUILD_LABEL="Majora’s Mask 3D: Recompiled   •   Alpha 0.1.3   •   Build 67";
    private final String previous;
    private final long start;
    private String last="";
    private long lastWrite=-10000;
    RecoveryLog(String previous,long start){
        this.start=start;
        String[] lines=previous.split("\\n");
        StringBuilder retained=new StringBuilder();
        for(int i=0;i<Math.min(15,lines.length);i++)
            if(!lines[i].isEmpty())retained.append(lines[i]).append('\n');
        this.previous=retained.toString();
    }
    String update(long now,long[] v,String stop,boolean force){
        if(!force && now-lastWrite<10000)return null;
        String totals=String.format(Locale.US,
            "cpuSlots=%d mesh=%d ui=%d sprite=%d audio=%d pipelineDraws=%d lastDraw=%08x lastCue=%08x saveReadsRecovered=%d backupErrors=%d",
            v[5],v[19],v[20],v[21],v[22],v[23],v[24],v[25],v[26],v[27]);
        if(v.length>28)totals+=" journalErrors="+v[28];
        if(stop!=null)totals+=" "+stop.replace('\n',' ');
        lastWrite=now;
        if(totals.equals(last))return null;
        last=totals;
        return report();
    }
    String report(){return RecoveryLog.BUILD_LABEL+" session "+start+" "+last+"\n"+previous;}
}
