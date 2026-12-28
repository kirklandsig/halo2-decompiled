// The parts that the page has added, in their order.
package android.view;

import java.util.ArrayList;
import java.util.List;

public class ViewGroup extends View {
    public final List<View> children = new ArrayList<>();
    public void addView(View child) { children.add(child); }
}
