// Which language the game speaks, and how the game is told.
package io.github.kirklandsig.halo2port;

final class LanguageChoice {
    boolean english;        // The game speaks English on every phone. Otherwise it speaks the phone's language.

    // The choice in words, for the report that a player shares. Empty while the game follows the phone.
    String words() {
        return english ? "chosen: the game in English" : "";
    }

    // The game's setting for this choice, its name and its value. phone is the code of the phone's language, such as "de",
    // as Locale.getLanguage() gives it. The game asks for its language as on a PC (port/runtime/console.c): it takes the
    // language of this setting, or English for one that it does not have.
    String[] settings(String phone) {
        return new String[] {"LANG", english ? "en" : phone};
    }
}
