package android.widget;

import android.view.View;

public class SeekBar extends View {
    public interface OnSeekBarChangeListener {
        void onProgressChanged(SeekBar bar, int progress, boolean player);
        void onStartTrackingTouch(SeekBar bar);
        void onStopTrackingTouch(SeekBar bar);
    }
    public void setMax(int max) {}
    public void setProgress(int progress) {}
    public void setOnSeekBarChangeListener(OnSeekBarChangeListener listener) {}
}
