// Stand in for the page or a part of it that can be tapped. findViewById makes a part when it is first asked for, and
// gives the same one from then on.
package android.view;

import android.widget.LinearLayout;
import java.util.HashMap;
import java.util.Map;

public class View {
    public interface OnClickListener { void onClick(View view); }

    private final Map<Integer, View> parts = new HashMap<>();
    private OnClickListener listener;

    @SuppressWarnings("unchecked")
    public <T extends View> T findViewById(int id) { return (T)parts.computeIfAbsent(id, key -> new LinearLayout()); }
    public void setOnClickListener(OnClickListener listener) { this.listener = listener; }
    public void tap() { listener.onClick(this); }
}
