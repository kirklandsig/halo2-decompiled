package android.widget;

import android.view.View;

public class Spinner extends View {
    private int selected;
    public void setAdapter(ArrayAdapter<?> adapter) {}
    public void setSelection(int place) { selected = place; }
    public int getSelectedItemPosition() { return selected; }
}
