// Makes an empty page, or an empty line of its list. View.findViewById makes the list and the button
// that restores the defaults when the page asks for them.
package android.view;

import android.widget.Button;
import android.widget.LinearLayout;

public class LayoutInflater {
    public View inflate(int layout, ViewGroup parent) { return new LinearLayout(); }
    public View inflate(int layout, ViewGroup parent, boolean attach) { return new Button(); }
}
