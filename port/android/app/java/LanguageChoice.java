// Choose the game's language for the next start and name it in the player's report.
package io.github.kirklandsig.halo2port;

final class LanguageChoice {
    // The places in the list are the console's numbers (port/runtime/console.c). The game takes 9, Portuguese,
    // as English, so the list ends at Chinese. Place 0 follows the phone.
    static final int PHONE = 0, ENGLISH = 1;
    private static final String[] NAMES = {
        "", "English", "Japanese", "German", "French", "Spanish", "Italian", "Korean", "Chinese"
    };

    private int number = PHONE;

    // A saved number outside the list counts as the phone's language.
    void choose(int number) {
        this.number = number >= PHONE && number < NAMES.length ? number : PHONE;
    }

    int number() {
        return number;
    }

    // The report names only a language the player chose.
    String words() {
        return number == PHONE ? "" : "chosen: the game in " + NAMES[number];
    }

    // Give the game either the phone's language code as before, or the console setting it reads first.
    String[] settings(String phone) {
        if (number == PHONE)
            return new String[] {"LANG", phone};
        return new String[] {"HALO2_PORT_LANGUAGE", Integer.toString(number)};
    }
}
