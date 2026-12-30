// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import java.util.Locale;

final class PerformanceText {
    private static String millis(long us) {
        return us <= 0 ? "–" : String.format(Locale.US,"%.1f",us/1000.0);
    }
    static String peakTimings(long[] data) {
        return "Peak ms   Game CPU " + millis(data[6]) + "   Render CPU " + millis(data[7])
                + "   GPU " + millis(data[8]) + "\nAudio " + millis(data[9])
                + " ms   Underruns " + (data[10] < 0 ? "–" : Long.toString(data[10]))
                + "   Frame gap " + millis(data[11]) + " ms";
    }
}
