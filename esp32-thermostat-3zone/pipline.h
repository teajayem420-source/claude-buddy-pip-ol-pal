// One thing Pip says on the screen: the sky, Pip's mood, the zone it is about (-1 none),
// whether it is a birthday (party hat), and the words. In a header so Arduino's automatic
// declarations can see it.
#pragma once
enum Mood { M_CALM, M_HAPPY, M_WARM, M_SLEEPY, M_PUZZLED, M_ALARM };
struct PipLine { int scene, mood, zone; bool party; char text[48]; };
