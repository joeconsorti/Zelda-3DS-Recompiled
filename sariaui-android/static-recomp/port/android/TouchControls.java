// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.content.Context;

final class TouchControls extends TouchOverlay {
    TouchControls(Context c,boolean editor){super(c,editor);}
    @Override boolean menuHit(int x,int y){return GameActivity.menuHit(x,y);}
}
