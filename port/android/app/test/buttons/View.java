// Stand in for the page or a part of it that can be tapped. findViewById makes a part when it is first asked for, and
// gives the same one from then on.
package android.view;

import android.widget.*;
import io.github.kirklandsig.halo2port.R;
import java.util.HashMap;
import java.util.Map;

public class View {
    public static final int VISIBLE = 0, GONE = 8;
    public interface OnClickListener { void onClick(View view); }

    private final Map<Integer, View> parts = new HashMap<>();
    private OnClickListener listener;
    private int id;

    private static View part(int id) {
        View part = switch (id) {
            case R.id.console_buttons -> new LinearLayout();
            case R.id.language -> new Button();
            case R.id.shading_ways, R.id.touch_modes, R.id.tilt_modes -> new RadioGroup();
            case R.id.touch_speed, R.id.touch_vertical, R.id.tilt_speed -> new SeekBar();
            case R.id.touch_speed_text, R.id.touch_vertical_text, R.id.tilt_speed_text -> new TextView();
            case R.id.double_tap_left, R.id.double_tap_right -> new Spinner();
            default -> new CheckBox();
        };
        part.id = id;
        return part;
    }

    @SuppressWarnings("unchecked")
    public <T extends View> T findViewById(int id) { return (T)parts.computeIfAbsent(id, View::part); }
    public int getId() { return id; }
    public void setVisibility(int value) {}
    public void setOnClickListener(OnClickListener listener) { this.listener = listener; }
    public void tap() { listener.onClick(this); }
}
