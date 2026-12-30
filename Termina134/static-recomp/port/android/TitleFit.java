package org.saria.termina;

import java.util.function.IntPredicate;

final class TitleFit {
    static int fit(int width,int height,IntPredicate fits){
        int lo=1,hi=Math.min(width,height);
        while(lo<hi){
            int mid=lo+(hi-lo+1)/2;
            if(fits.test(mid))lo=mid;else hi=mid-1;
        }
        return lo;
    }
}
