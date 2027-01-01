"""Check the activities, the game's window and the settings page in the app's Android resources."""

from xml.etree import ElementTree

android = "{http://schemas.android.com/apk/res/android}"
manifest = ElementTree.parse("AndroidManifest.xml")
assert {p.get(android + "name") for p in manifest.iter("uses-permission")} == {
    "android.permission.VIBRATE", "android.permission.INTERNET", "android.permission.CHANGE_WIFI_MULTICAST_STATE"}
print("PASS only vibration, sockets and the Wi-Fi multicast lock")
activities = {a.get(android + "name"): a for a in manifest.iter("activity")}
assert activities[".Play"].get(android + "process") == ":game"
print("PASS game process separate from file import")
for activity in (".Play", ".Main", ".ArrangePage"):
    # Android can recreate the activity for a change outside this list. The player can make
    # some of these changes in the phone's settings while the game is paused.
    changes = set(activities[activity].get(android + "configChanges").split("|"))
    required = {"orientation", "screenSize", "screenLayout", "smallestScreenSize", "uiMode", "density", "fontScale",
                "keyboard", "keyboardHidden", "navigation", "touchscreen", "locale", "layoutDirection", "colorMode",
                "grammaticalGender", "fontWeightAdjustment"}
    assert required <= changes, (activity, required - changes)
print("PASS display and input changes keep all three activities")
print("PASS another language, bold text and other colors of the phone keep all three activities")

# The picture leaves out the strip beside the phone's camera (Play.java), and the background of the window shows there.
styles = {s.get("name"): s for s in ElementTree.parse("res/values/styles.xml").iter("style")}
style = styles[activities[".Play"].get(android + "theme", "").removeprefix("@style/")]
items = {item.get("name"): item.text for item in style.iter("item")}
assert items["android:windowBackground"] == "@android:color/black", items
print("PASS the game's window is black where no picture is")

# The page that arranges the touch buttons shows them where they are in play only in a window like the game's. It belongs to
# the first page's process, which has the settings.
for name in ("theme", "screenOrientation"):
    assert activities[".ArrangePage"].get(android + name) == activities[".Play"].get(android + name), name
assert activities[".ArrangePage"].get(android + "process") is None
print("PASS the page that arranges the touch buttons has the game's kind of window")

# The language button opens a list in console order. Its first line follows the phone.
page = ElementTree.parse("res/layout/settings.xml")
controls = {view.get(android + "id"): view for view in page.iter()}
assert "@+id/english" not in controls
language = controls["@+id/language"]
assert language.tag == "Button" and language.get(android + "textAllCaps") == "false"
texts = ElementTree.parse("res/values/strings.xml")
cores = controls["@+id/fast_cores"]
assert cores.tag == "CheckBox" and cores.get(android + "text") == "@string/fast_cores"
assert texts.findtext("string[@name='fast_cores']") == "Keep the game on the fast processor cores (a try-out)"
both = controls["@+id/fire_both"]
assert both.tag == "CheckBox" and both.get(android + "text") == "@string/fire_both"
assert texts.findtext("string[@name='fire_both']") == "Fire both weapons with one button"
link = controls["@+id/system_link"]
assert link.tag == "CheckBox" and link.get(android + "text") == "@string/system_link"
assert texts.findtext("string[@name='system_link']") == "System Link in your Wi-Fi"
names = [item.text.replace("\\'", "'") for item in texts.findall("string-array[@name='languages']/item")]
assert names == ["The phone's language", "English", "日本語", "Deutsch", "Français", "Español", "Italiano", "한국어", "中文"], names
print("PASS one language button, the phone first and each language in its own words")

# The hint must distinguish steering on the other half from holding a button on either half.
# TouchTest.differentFingers and steering check the corresponding gestures.
assert any(view.get(android + "text") == "@string/double_tap_about" for view in page.iter("TextView"))
hint = texts.findtext("string[@name='double_tap_about']")
assert "other half" in hint and "either half" in hint, hint
print("PASS the double tap hint explains where to steer and when a button can stay down")
