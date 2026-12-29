package io.github.kirklandsig.halo2port;

import android.content.*;
import android.media.*;
import android.os.Build;

// Tell Play when audio focus allows the game to run.
// After an unplug or permanent focus loss, wait for the player to resume.
final class Sound extends BroadcastReceiver {
    private final Play activity;
    private final AudioManager manager;
    private final AudioFocusRequest request;
    private boolean listening, blocked;

    Sound(Play activity) {
        this.activity = activity;
        manager = activity.getSystemService(AudioManager.class);
        AudioAttributes game = new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).build();
        request = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(game).setWillPauseWhenDucked(true)
                .setOnAudioFocusChangeListener(this::focus).build();
        // Remember an unplug even while the game is in the background.
        IntentFilter noisy = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        if (Build.VERSION.SDK_INT >= 33)
            activity.registerReceiver(this, noisy, Context.RECEIVER_NOT_EXPORTED);
        else
            activity.registerReceiver(this, noisy);
    }

    // Ask for audio focus as the activity comes to the front.
    // If the player has to resume the game first, show the message instead.
    void start() {
        listening = true;
        if (blocked)
            activity.sound(false, R.string.paused);
        else
            request();
    }

    void request() {
        if (!listening)
            return;
        blocked = manager.requestAudioFocus(request) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
        activity.sound(!blocked, blocked ? R.string.paused : 0);
    }

    // Give up audio focus and prevent the game from resuming automatically.
    // Only the player's Resume brings the sound back.
    void block() {
        blocked = true;
        manager.abandonAudioFocusRequest(request);
    }

    // Give up audio focus as the activity leaves the front. start() can follow.
    void close() {
        if (!listening)
            return;
        listening = false;
        manager.abandonAudioFocusRequest(request);
    }

    void destroy() {
        activity.unregisterReceiver(this);
    }

    // Pause or run the game as the audio focus changes. After a short loss the game goes on by itself
    // when the focus is back. After a permanent loss it waits for the player.
    private void focus(int change) {
        if (listening && !blocked) {
            blocked = change == AudioManager.AUDIOFOCUS_LOSS;
            activity.sound(change == AudioManager.AUDIOFOCUS_GAIN, blocked ? R.string.paused : 0);
        }
    }

    public void onReceive(Context context, Intent intent) {
        if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) {
            block();
            if (listening)
                activity.sound(false, R.string.paused);
        }
    }
}
