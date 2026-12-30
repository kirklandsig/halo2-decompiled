// The player chooses whether the graphics chip finishes the corners of triangles with lighter shading.
// A clear box leaves the phone's usual method in place.
package io.github.kirklandsig.halo2port;

final class ChipCornersChoice {
    boolean on;

    String words() {
        return on ? "chosen: finish triangles on the graphics chip" : "";
    }

    String[] settings() {
        return on ? new String[] {"HALO2_PORT_VULKAN_CORNERS", "chip"} : new String[0];
    }
}
