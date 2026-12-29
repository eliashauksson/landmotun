# Task for the texts of S49e (planes to choose from)

Readers: people who use the app and have never flown in it. Plain, short sentences.

## Facts

- "Fly" or `F` opens two cards beside "Fly", each with a picture, the plane's name and its speed at the start. A click on a card, or `1` (small plane) or `2` (jet), chooses. Then a click on the land starts the flight there. The choice stays until the app is closed; the small plane is the first one. No change of plane in the air: `Esc`, "Fly", choose, click.
- The small plane starts level 450 m above the ground at 220 km/h with the motor at 75 %. At full motor it reaches about 246 km/h.
- The jet starts level 1,500 m above the ground at 900 km/h with the motor at 50 %. At full motor it reaches about 1,280 km/h. It crosses the default map of 51.2 km in about 3.5 minutes at its starting speed, the small plane in 14.
- The keys are the same in both. `W` now pushes as hard as `S` pulls.
- Loop, `S` held at full motor from cruising speed: small plane about 13 s and 160 m above the start of the loop; jet about 15 s and 1,000 m.
- Loop downwards, `W` held right after the start: small plane about 14 s and 290 m of height; jet about 17 s and 1,330 m. It fits between the start and flat land as high as the place of the start; over land that rises it may not.
- Roll, `D` or `A` held: small plane about 5 s, jet about 2 s.
- Without a key the small plane keeps its height up to a bank of about 60 degrees, the jet up to about 80. Beyond that the nose drops.
- The jet turns wide at a gentle bank. For a quick turn: roll it steeply on its side, then hold `S`; half a circle then takes about 7 s.
- The small plane stalls when it is slow and `S` is held too long. The jet does not stall.
- After a crash the plane is in the air again as high above the same place as at a start, after 1.5 seconds.

## Interface text, present versions in src/io/settings_help.cpp

- the entries "fly" and "planes" of the section "view": a first line and a longer text each, as long as now at most
- the key list's line for `1 and 2`: at most 45 characters
- the title of the cards: "Choose a plane, then click the land": at most 40 characters
- the text at the mouse: "click the land to start in the small plane" / "in the jet"

## README.md

The section "Flying", the line "Fly over the land" and the row `1 and 2` of the key table, which must say the same as the key list. At most 60 words more than now.
