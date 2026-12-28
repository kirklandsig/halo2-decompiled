// Lists of texts, long enough for every button of a controller, each text with its place.
package android.content.res;

import android.view.KeyEvent;

public class Resources {
    public String[] getStringArray(int list) {
        String[] texts = new String[KeyEvent.KEYCODE_BUTTON_MODE - KeyEvent.KEYCODE_BUTTON_A + 1];
        for (int i = 0; i < texts.length; i++)
            texts[i] = "name " + i;
        return texts;
    }
}
