package android.app;

import android.content.Context;
import android.content.Intent;
import android.hardware.SensorManager;
import android.view.LayoutInflater;

public class Activity extends Context {
    public LayoutInflater getLayoutInflater() { return new LayoutInflater(); }
    public <T> T getSystemService(Class<T> type) { return type.cast(new SensorManager()); }
    public void startActivityForResult(Intent intent, int request) { throw new AssertionError(request); }
}
