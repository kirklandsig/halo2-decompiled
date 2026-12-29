// Stand in for a part of the page that holds others. children has them in the order in which the page added them.
package android.view;

import java.util.ArrayList;
import java.util.List;

public class ViewGroup extends View {
    public final List<View> children = new ArrayList<>();
    public void addView(View child) { children.add(child); }
}
