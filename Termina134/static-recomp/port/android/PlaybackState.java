// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

// Main-thread state. A replacement surface may arrive before or after resume.
// Neither event should undo a pause requested from the in-game settings.
final class PlaybackState {
    boolean resumed, ready, pauseOpen;
    private boolean ended;
    boolean playing() { return resumed && ready && !pauseOpen && !ended; }
    boolean ended() { return ended; }
    void end() { ended=true; }
}
