// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;
import java.util.Locale;

/** Only the journal worker writes to disk. Time comes from rendered audio frames. */
final class AudioWatch {
    static final int FIRST=31, SLOTS=64;
    private final long[] previous=new long[SLOTS];
    private static String describe(int slot,long key){
        return String.format(Locale.ROOT,"slot=%d cue=%08x owner=%08x seconds=%d",
                slot,0x01000000|((key>>>32)&65535),key&0xffffffffL,key>>>48);
    }
    static String snapshot(long[] values){
        StringBuilder s=new StringBuilder();
        for(int i=0;i<SLOTS;i++){
            long key=values[FIRST+i];
            if(key!=0)s.append("\n").append(describe(i,key));
        }
        return s.length()==0?" none":s.toString();
    }
    String sample(long[] values){
        StringBuilder events=new StringBuilder();
        for(int i=0;i<SLOTS;i++){
            long old=previous[i],now=values[FIRST+i];
            long before=old>>>48,age=now>>>48;
            boolean changed=((old^now)<<16)!=0 || age<before;
            if(changed && before>=8)events.append(" ended ").append(describe(i,old));
            if(age>=8 && (changed || before<8 || before/30!=age/30))
                events.append(" sustained ").append(describe(i,now));
            previous[i]=now;
        }
        return events.length()==0?null:"AUDIO_WATCH frame="+values[0]+events;
    }
}
