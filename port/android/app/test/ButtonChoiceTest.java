// Exercise the choice of the controller's buttons: changing places, restoring the default buttons, saving and reading.
package io.github.kirklandsig.halo2port;

import java.io.File;
import java.util.*;
import javax.xml.parsers.DocumentBuilderFactory;
import org.w3c.dom.*;

import static io.github.kirklandsig.halo2port.ButtonChoice.*;

final class ButtonChoiceTest {
    // Each of the console's buttons has one button, no two have the same, and the saved text gives the same again.
    private static void checkWhole(ButtonChoice choice) {
        Set<Integer> used = new HashSet<>();
        ButtonChoice read = ButtonChoice.read(choice.text());
        for (ConsoleButton one : ConsoleButton.values()) {
            int button = choice.button(one);
            assert isButton(button) && used.add(button) && choice.consoleButton(button) == one;
            assert read.button(one) == button;
        }
    }

    private static void changePlaces() {
        ButtonChoice choice = new ButtonChoice();
        checkWhole(choice);
        assert choice.text().isEmpty() && choice.words().isEmpty();
        assert choice.consoleButton(BUTTON_L1) == ConsoleButton.WHITE && choice.consoleButton(BUTTON_R1) == ConsoleButton.BLACK;

        choice.set(ConsoleButton.A, BUTTON_B);
        assert choice.consoleButton(BUTTON_B) == ConsoleButton.A && choice.consoleButton(BUTTON_A) == ConsoleButton.B;
        assert choice.text().equals("A=97 B=96") && choice.words().equals("controller buttons: A is B, B is A");
        choice.set(ConsoleButton.A, BUTTON_B);
        assert choice.text().equals("A=97 B=96");
        choice.set(ConsoleButton.LEFT_TRIGGER, BUTTON_THUMBL);
        assert choice.consoleButton(BUTTON_L2) == ConsoleButton.LEFT_STICK;
        assert choice.words().equals("controller buttons: A is B, B is A, left trigger is L3, left stick is L2");
        checkWhole(choice);
        choice.reset();
        assert choice.text().isEmpty();
        checkWhole(choice);
        System.out.println("PASS two buttons change places, and all go back to the start");
    }

    // Check that assigning an unused controller button frees the old one for another console button.
    // Then try 5,000 random assignments across all 31 controller buttons. After each change,
    // check that every console button has a distinct assignment that survives saving and reading.
    private static void otherButtons() {
        ButtonChoice choice = new ButtonChoice();
        choice.set(ConsoleButton.A, BUTTON_16);
        assert choice.consoleButton(BUTTON_16) == ConsoleButton.A && choice.consoleButton(BUTTON_A) == null;
        assert choice.words().equals("controller buttons: A is button 16");
        choice.set(ConsoleButton.X, BUTTON_A);
        assert choice.consoleButton(BUTTON_A) == ConsoleButton.X && choice.consoleButton(BUTTON_X) == null;
        checkWhole(choice);

        List<Integer> all = new ArrayList<>();
        for (int code = 0; code <= BUTTON_16; code++)
            if (isButton(code))
                all.add(code);
        assert all.size() == 31 && !isButton(BUTTON_16 + 1);
        Random random = new Random(986);
        ConsoleButton[] console = ConsoleButton.values();
        for (int i = 0; i < 5000; i++) {
            ConsoleButton wanted = console[random.nextInt(console.length)];
            int button = all.get(random.nextInt(all.size()));
            choice.set(wanted, button);
            assert choice.button(wanted) == button;
            checkWhole(choice);
        }
        System.out.println("PASS 5,000 choices among 31 buttons: none of the console's without one, none twice");
    }

    // A text that text() would not write gives no choice at all, also where a part of it could be read.
    private static void brokenTexts() {
        for (String text : new String[] {null, "", " ", "A", "A=", "=97", "A=B", "A=97", "A=97 B=97", "A=97 B=96 X",
                "A=97 B=96 WHEEL=102", "A=4 B=96", "A=-1", "A=99999999999", "{}", "A:97 B:96", "A=97=bad B=96",
                "A=99 X=96 A=97 B=96 X=99", "B=96 A=97", "A=+97 B=96", "A=97 B=96 ", "A=97  B=96"})
            assert ButtonChoice.read(text).text().isEmpty() : text;
        System.out.println("PASS a broken text gives the buttons of the start");
    }

    // Check that strings.xml has one name for each console button and each controller button from A through Mode.
    // The page finds each name by its position in the list. It shows the other 16 controller buttons by number.
    private static void nameCounts() throws Exception {
        Map<String, Integer> sizes = new HashMap<>();
        NodeList arrays = DocumentBuilderFactory.newInstance().newDocumentBuilder()
                .parse(new File("res/values/strings.xml")).getElementsByTagName("string-array");
        for (int i = 0; i < arrays.getLength(); i++) {
            Element array = (Element)arrays.item(i);
            sizes.put(array.getAttribute("name"), array.getElementsByTagName("item").getLength());
        }
        assert sizes.get("console_buttons") == ConsoleButton.values().length;
        assert sizes.get("controller_buttons") == BUTTON_MODE - BUTTON_A + 1;
        System.out.println("PASS as many names in the app's texts as buttons");
    }

    static void run() throws Exception {
        changePlaces();
        otherButtons();
        brokenTexts();
        nameCounts();
    }
}
