// Stand in for the page's window. It counts the events that the page passed on to Android, and Back closes it as Android
// does it: at the release, and only if the press came to the window too.
package android.app;

import android.content.Context;
import android.content.DialogInterface;
import android.view.*;

public class AlertDialog implements DialogInterface {
    public static AlertDialog latest;
    public View view;
    public int passedOn;
    private final Context context;
    private boolean showing, backPressed;
    private OnClickListener positive;
    private OnDismissListener closed;

    public static class Builder {
        private final AlertDialog dialog;
        public Builder(Context context) { dialog = new AlertDialog(context); }
        public Builder setTitle(int text) { return this; }
        public Builder setView(View page) { dialog.view = page; return this; }
        public Builder setSingleChoiceItems(CharSequence[] items, int selected, OnClickListener listener) { return this; }
        public Builder setNegativeButton(int text, OnClickListener listener) { return this; }
        public Builder setPositiveButton(int text, OnClickListener listener) { dialog.positive = listener; return this; }
        public Builder setOnDismissListener(OnDismissListener listener) { dialog.closed = listener; return this; }
        public AlertDialog show() { dialog.show(); return dialog; }
    }

    protected AlertDialog(Context context) { this.context = context; }

    public Context getContext() { return context; }
    public LayoutInflater getLayoutInflater() { return new LayoutInflater(); }
    public void setTitle(int text) {}
    public void setView(View view) { this.view = view; }
    public void setButton(int which, CharSequence text, DialogInterface.OnClickListener listener) {}
    public void show() { showing = true; latest = this; }
    public boolean isShowing() { return showing; }
    public void cancel() { dismiss(); }
    public void dismiss() {
        showing = false;
        if (closed != null)
            closed.onDismiss(this);
    }

    public void ok() {
        assert showing;
        positive.onClick(this, BUTTON_POSITIVE);
        dismiss();
    }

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
