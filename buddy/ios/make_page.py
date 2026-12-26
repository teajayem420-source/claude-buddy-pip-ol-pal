#!/usr/bin/env python3
"""Refreshes the iPhone app's files from Pip's shared files. Run it on the Mac after changing Pip's page,
jokes, outfits, Q20 brain or Hangman words, then build again in Xcode:
    python3 buddy/ios/make_page.py
"""
import json
import os
import re
import shutil

IOS = os.path.dirname(os.path.abspath(__file__))
BUDDY = os.path.dirname(IOS)


def read(name):
    return open(os.path.join(BUDDY, name), encoding="utf-8-sig").read()


def js(v):
    return json.dumps(v).replace("</", "<\\/")


# 1. the app's page, with all of Pip's data bundled in (works anywhere, no PC needed)
festive = json.loads(read("pip-festive.json"))
data = {"festive": festive, "q20": json.loads(read("pip-q20.json")), "hangman": read("pip-hangman.txt"), "jokes": read("pip-jokes.txt")}
page = read("pip-phone.html")
at = page.index("<script>")
page = page[:at] + "<script>window.PIP_LOCAL = %s;</script>\n" % js(data) + page[at:]
os.makedirs(os.path.join(IOS, "Pip", "web"), exist_ok=True)
open(os.path.join(IOS, "Pip", "web", "index.html"), "w", encoding="utf-8").write(page)

shutil.copy(os.path.join(BUDDY, "pip-gadgets.json"), os.path.join(IOS, "Pip", "pip-gadgets.json"))   # what gadgets look like over the air (SquachWatch-CYD, GPL-3.0)

# 2. the widget's own copies of the outfits and jokes
for name in ("pip-festive.json", "pip-jokes.txt"):
    shutil.copy(os.path.join(BUDDY, name), os.path.join(IOS, "PipWidget", name))

# 3. the outfit list in the widget's settings
lines = ["// Made by make_page.py from pip-festive.json. Don't edit by hand.", "import AppIntents", "",
         "enum OutfitChoice: String, AppEnum {", '    case nude = ""']
names = ["        .nude: \"Nude\","]
for ev in festive["events"]:
    case = "o_" + re.sub(r"[^A-Za-z0-9]", "_", ev["id"])
    lines.append("    case %s = %s" % (case, json.dumps(ev["id"])))
    names.append("        .%s: %s," % (case, json.dumps(ev["name"])))
lines += ["", '    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Outfit"',
          "    static var caseDisplayRepresentations: [OutfitChoice: DisplayRepresentation] = ["] + names + ["    ]", "}", ""]
# 4. Pip's colours (outfits go on top of any colour)
lines += ["enum SkinChoice: String, AppEnum {", '    case minty = ""']
names = ["        .minty: \"Pip\","]
for sk in festive.get("skins", []):
    case = "c_" + re.sub(r"[^A-Za-z0-9]", "_", sk["id"])
    lines.append("    case %s = %s" % (case, json.dumps(sk["id"])))
    names.append("        .%s: %s," % (case, json.dumps(sk["name"])))
lines += ["", '    static var typeDisplayRepresentation: TypeDisplayRepresentation = "Colour"',
          "    static var caseDisplayRepresentations: [SkinChoice: DisplayRepresentation] = ["] + names + ["    ]", "}", ""]
open(os.path.join(IOS, "PipWidget", "Outfits.swift"), "w", encoding="utf-8").write("\n".join(lines))
print("Updated the iPhone app's page, the widget's outfits, colours and jokes.")
