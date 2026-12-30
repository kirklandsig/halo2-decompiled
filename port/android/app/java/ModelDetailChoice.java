// The player can choose the game's simpler four-player models for solo play.
// A clear box restores "full" detail. SettingsPage sends a value only after the player saves the choice.
package io.github.kirklandsig.halo2port;

final class ModelDetailChoice {
    boolean simpler;

    String words() {
        return simpler ? "simpler models (four-player detail)" : "";
    }

    String[] settings() {
        return new String[] {"HALO2_PORT_MODEL_DETAIL", simpler ? "four" : "full"};
    }
}
