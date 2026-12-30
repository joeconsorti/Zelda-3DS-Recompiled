package org.saria.termina;

public class TimingTextTest {
    public static void main(String[] args) {
        long[] a = new long[13];
        a[6] = 7700;
        a[7] = 3800;
        a[8] = 12700;
        a[9] = 1250;
        a[10] = 3;
        a[11] = 41200;
        String s = PerformanceText.peakTimings(a);
        assert s.contains("Game CPU 7.7") && s.contains("Render CPU 3.8");
        assert s.contains("GPU 12.7") && s.contains("Audio 1.3 ms");
        assert s.contains("Underruns 3") && s.contains("gap 41.2 ms");
        a[8] = 0;
        a[10] = -1;
        s = PerformanceText.peakTimings(a);
        assert s.contains("GPU –") && s.contains("Underruns –");
        System.out.println("Peak timing labels and missing counters passed");
    }
}
