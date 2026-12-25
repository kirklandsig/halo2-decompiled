"""Activity lifetime requirements for a running game and a long import."""

from xml.etree import ElementTree

android = "{http://schemas.android.com/apk/res/android}"
activities = {a.get(android + "name"): a for a in ElementTree.parse("AndroidManifest.xml").iter("activity")}
assert activities[".Play"].get(android + "process") == ":game"
print("PASS game process separate from file import")
for activity in (".Play", ".Main"):
    changes = set(activities[activity].get(android + "configChanges").split("|"))
    required = {"orientation", "screenSize", "screenLayout", "smallestScreenSize", "uiMode",
                "density", "fontScale", "keyboard", "keyboardHidden", "navigation", "touchscreen"}
    assert required <= changes, (activity, required - changes)
print("PASS display and input changes keep both activities")
