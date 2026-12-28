// A part of the page that can be tapped. The page itself makes each part when it is first asked for.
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
