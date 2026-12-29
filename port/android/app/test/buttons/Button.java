// Stand in for a line of the page. text is what a player reads there.
package android.widget;

import android.view.View;

public class Button extends View {
    public String text;
    public void setText(CharSequence text) { this.text = text.toString(); }
}
