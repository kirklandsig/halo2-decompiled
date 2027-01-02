package android.widget;

import android.view.View;

// Use each child's place in the list as its ID.
public class RadioGroup extends View {
    private int checked;
    public View getChildAt(int index) { return findViewById(index); }
    public int indexOfChild(View child) { return child.getId(); }
    public void check(int id) { checked = id; }
    public int getCheckedRadioButtonId() { return checked; }
}
