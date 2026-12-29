// Check each language's console number and its name in the report without an Android SDK.
package io.github.kirklandsig.halo2port;

import java.util.Arrays;

public class LanguageChoiceTest {
    private static void followsPhone(LanguageChoice choice) {
        assert choice.number() == 0 && choice.words().isEmpty();
        for (String phone : new String[] {"de", "ja", "pt", "sv"})
            assert Arrays.equals(choice.settings(phone), new String[] {"LANG", phone});
    }

    public static void main(String[] args) {
        LanguageChoice choice = new LanguageChoice();
        followsPhone(choice);
        String[] languages = {"English", "Japanese", "German", "French", "Spanish", "Italian", "Korean", "Chinese"};
        for (int number = 1; number <= languages.length; number++) {
            choice.choose(number);
            assert choice.number() == number;
            assert Arrays.equals(choice.settings("sv"), new String[] {"HALO2_PORT_LANGUAGE", Integer.toString(number)});
            assert choice.words().equals("chosen: the game in " + languages[number - 1]);
        }
        for (int number : new int[] {0, -1, 9, 100}) {
            choice.choose(LanguageChoice.ENGLISH);
            choice.choose(number);
            followsPhone(choice);
        }
        System.out.println("PASS eight console languages and their report lines, the phone at first and for an unknown number");
    }
}
