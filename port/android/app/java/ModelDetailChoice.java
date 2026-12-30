// The phone offers the largest of the original game's reductions in detail.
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
