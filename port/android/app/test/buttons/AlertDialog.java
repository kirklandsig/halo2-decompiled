// Stand in for the page's window. It counts the events that the page passed on to Android, and Back closes it as Android
// does it: at the release, and only if the press came to the window too.
package android.app;

import android.content.Context;
import android.content.DialogInterface;
import android.view.*;

public class AlertDialog implements DialogInterface {
    public View view;
    public int passedOn;
    private final Context context;
    private boolean showing, backPressed;

    protected AlertDialog(Context context) { this.context = context; }

    public Context getContext() { return context; }
    public LayoutInflater getLayoutInflater() { return new LayoutInflater(); }
    public void setTitle(int text) {}
    public void setView(View view) { this.view = view; }
    public void setButton(int which, CharSequence text, DialogInterface.OnClickListener listener) {}
    public void show() { showing = true; }
    public boolean isShowing() { return showing; }
    public void cancel() { showing = false; }
    public void dismiss() { showing = false; }

    public boolean dispatchKeyEvent(KeyEvent event) {
        passedOn++;
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            if (event.getAction() == KeyEvent.ACTION_UP && backPressed)
                cancel();
            backPressed = event.getAction() == KeyEvent.ACTION_DOWN;
        }
        return false;
    }

    public boolean dispatchGenericMotionEvent(MotionEvent event) {
        passedOn++;
        return false;
    }
}
