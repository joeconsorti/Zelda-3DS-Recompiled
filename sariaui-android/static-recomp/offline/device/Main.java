// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.offline.check;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

public final class Main extends Activity {
    private native String check();
    private TextView output;
    private Button run, copy;

    private TextView label(LinearLayout panel, String value, int size, int color) {
        TextView v = new TextView(this);
        v.setText(value);
        v.setTextSize(size);
        v.setTextColor(color);
        v.setLineSpacing(0, 1.2f);
        panel.addView(v);
        return v;
    }

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().setStatusBarColor(0xff102725);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(0xff102725);
        scroll.setFitsSystemWindows(true);
        LinearLayout panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        int pad=(int)(24*getResources().getDisplayMetrics().density);
        panel.setPadding(pad,pad*2,pad,pad*2);
        scroll.addView(panel);
        label(panel,"S A R I A    /    U S   R E V   1",13,0xffa2d9ba);
        label(panel,"Native checks",30,0xffebf5ea);
        label(panel,"\nRuns the ARM64 initializers and Vulkan tests from this package. Gameplay and save files are outside this test.\n",16,0xffc9d7d0);
        run = new Button(this);
        run.setText("Run checks");
        run.setOnClickListener(v -> start());
        panel.addView(run);
        copy = new Button(this);
        copy.setText("Copy results");
        copy.setVisibility(View.GONE);
        copy.setOnClickListener(v -> {
            getSystemService(ClipboardManager.class).setPrimaryClip(
                ClipData.newPlainText("Saria native checks", output.getText()));
            Toast.makeText(this,"Copied",Toast.LENGTH_SHORT).show();
        });
        panel.addView(copy);
        output=label(panel,"",15,0xffebf5ea);
        output.setTextIsSelectable(true);
        output.setTypeface(Typeface.MONOSPACE);
        setContentView(scroll);
        start();
    }

    private void start() {
        copy.setVisibility(View.GONE);
        run.setEnabled(false);
        output.setText("\nRunning ARM64 and Vulkan checks…");
        new Thread(() -> {
            String value;
            try {
                System.loadLibrary("saria_checks");
                value=check();
            } catch (LinkageError | RuntimeException error) {
                value="Unable to run checks\n"+error;
            }
            final String message=value;
            runOnUiThread(() -> {
                if (isDestroyed()) return;
                output.setText("\n"+message);
                copy.setVisibility(View.VISIBLE);
                run.setEnabled(true);
            });
        }).start();
    }
}
