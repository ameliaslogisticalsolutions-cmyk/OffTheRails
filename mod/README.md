# Leonida: Off The Rails (beta)

Drive the trains of Leonida! Take over a passing train or spawn your own, pick up passengers for pay, uncouple and run around
your cars, and explore yards and sidings the game's own trains can't reach. You can even put your car or truck on the rails.
Story mode only, for Linux with the PengVIn launcher.

Created by **Amelia**. This mod was made with AI assistance.

**This is a beta. It can freeze or crash the game, so save before you try it.** Thank you for helping to find what is broken.

## Install

You need:

- Your own copy of the game, version **1.0.2.1**. In another version, own track, spawning, going on the rails with a car, and coupling stay off.
- **VISE**, from PengVIn's mod browser. It pays you and shows the job's messages. Without it, this mod does not load.
- A Linux system from about 2024 or newer (glibc 2.38, as in Ubuntu 24.04 or Fedora 39). On an older one the mod does not load.

1. Put the `OffTheRails` folder in your mods folder (PengVIn Launcher, **Mods** tab shows which one).
2. Turn on **VISE** and **Leonida: Off The Rails** in that tab, then start the game.

**If you tried the test mods:** delete the `DepotTest`, `HiRail`, `CouplingTest` and `TrainDriver` folders from your mods folder, but
leave the `.pengvin` folder alone. Your nodes and removed rail cars are copied from it the first time, and the old files stay as
they are. While DepotTest or HiRail is still there, the train menu, own track and Hi-Rail stay off.

To remove the mod, get off the train, turn **Own track** off, quit the game and delete the `OffTheRails` folder.

## What to test

Worked in the game so far: driving, the cabs, stops and pay, crossing gates, the metro, uncoupling and coupling. Own track with its
switches, and spawning and deleting a train work in the game as part of this mod too, on one computer. Cars on the rails worked as
a separate mod, and **have not been tried in the game as part of this one yet**.

**New in 0.6.4, tested outside the game only:**

- **Couple by touching.** Drive into waiting cars at walking pace and they couple by themselves. Cars you have just uncoupled do not, until
  you have moved 1 metre away from them. Turn **Couple by touching** off in the settings if you would rather press U.

**New in 0.6.3, tested outside the game only:**

- **Signals.** The cab shows the next signal, and what it is about. The game's trains wait at the signal bridges and at the ends of
  passing loops while the track ahead of them is taken. They may ignore it or stop in odd places. If they do, turn **Signals** off in the
  settings and send `OffTheRails.log`.
- **The dock delivery.** The cars now go beside the shelter, before the road, and the cars you take back wait there too. Four cars
  and the locomotive fit without standing on the road. The arch shows where the rear of your locomotive stops.

**New in 0.6.2, tested outside the game only:** the game crashed once in 0.6.0, on a missing check of its own in the way it plans a train's
route. The mod now steps in there. If you see a line with "guard: the game found no way" in the log, please send it.

**Fixed in 0.6.1, tested outside the game only:** a switch right after a crossover can be chosen now, a switch no longer opens and closes
while you go back and forth in front of it, and the dots to your destination should show on the map.

**New in 0.6.0, and not tried in the game at all yet:** the arch that shows where to stop, splitting a train between any two cars and
picking up more, cars that wait on side tracks, the track editor, track packs, showing nodes in the world, the lines in the cab with E
for the next switch, the dots on the map, and the new look. Save before you try them.

Please try these most, and expect trouble:

- The whole mod together, on a computer other than ours.
- Switches on the main line: they should close again once your whole train is clear, so that the game's trains do not follow you.
- Whether the destination, the distance and the next switch in the cab are right, and whether the dots on the map follow the track.
- Own track in every yard, and rail cars that should be hidden from far away.
- Whether the red glow sits on the lamps at crossings.
- Cars and trucks on steep rails.

Known problems:

- Turn **Own track** off before you load a save or quit the game.
- Do not delete a train with another mod's menu or object editor, the game may freeze. For a train you spawned here, use
  **Delete my train** in the train menu.
- Trains hardly ever derail in corners. The setting for it is off, because it may freeze the game.
- The bell at crossings may be the mod's own and not the game's.
- After a car hits the end of the rails hard, it may lean until you take it off.
- The controller has no button for the train menu, U or I.

## Report a bug

Copy `.pengvin/logs/OffTheRails.log` from your mods folder **before you start the game again**. Then report it at
https://github.com/ameliaslogisticalsolutions-cmyk/OffTheRails/issues and attach that log. Everyone can read reports there. Please include:

1. The version, **0.6.4 beta**, and your Linux system.
2. What you did just before, what you expected, and what happened. Say if the game froze, crashed or went on.
3. Where it was: the closest station or town. A screenshot or short video helps.
4. Your other mods, and whether it also happens without them.

This mod does not write your name or your folders into that log. Other logs, such as the launcher's, may have your user name
in them, so look before you send those.

## Drive

Stand next to the front of a train, by the driver, then press **T**. The driver is put out where
you stood, and you sit in their seat. They stay out when you hand the train back.

If nobody drives the train and it stands still, you take its empty cab. A metro has one at each end, and you get the closer one. If there is no cab close by, you get a seat in the nearest passenger
car instead. If there is neither, you ride where you stand.

| | Keyboard | Controller |
| --- | --- | --- |
| Take over / stop and hand back | T | D-pad left + Y |
| Power | W | Right trigger |
| Brake, then reverse | S | Left trigger |
| Emergency brake | Space | Right shoulder |
| Whistle | G | Left stick click |
| Change to the cab at the other end, while stopped | X | D-pad right + Y |
| Uncouple or couple cars | U | |
| Go on or off the rails, in a car or truck | I | |
| Start or end a freight run | J | |
| Train menu, with a page for all the controls | F12 | |
| Change the next switch from the cab, or the one you stand next to | E | |
| Change how you sit | End | |
| Move your seat forward, back, left, right | Arrow keys | |
| Move your seat up, down | Page Up, Page Down | |
| Turn your seat around | Home | |

You start in the game's own driver seat. If that puts you somewhere odd, such as the middle of the
engine, press **End**: the mod then holds you at the end of the train nearest to where you got on, and
the arrow keys, Page Up, Page Down and Home move that seat. The mod remembers both. To ride standing where you are instead, turn off **Sit in the train** in the settings.

Forwards is always the way the driver looks, also in a cab at the other end of the train.

Pressing T while driving stops the train and holds it for 10 seconds. From the cab you are put down
beside the train, on the side you got on, so stop at a platform or on level ground, not on a bridge. Do this
before you turn the mod off, or you may stay fixed to the seat.
To change direction, stop, let go, then press again. W, S, Space and G only control the train while
you drive. The mod lets go of the train if it gets more than 120 metres away from you.

Top speed, top speed in reverse, power, brakes, reach and km/h or mph are in **Pause > Settings > PengVIn > Mods**, where
the T, U, I, J and F12 keys can be changed too.

## What you see in the cab

- **Where you are heading**, and how far it is along the track: the next station on the way, or the next place of a freight run. If that
  lies the other way, it says so.
- **The next switch**: how far it is, which way it is set and where that leads. It turns amber when it is not the way to your freight
  job. **E** changes it, up to 12 metres before you reach it.
- **One warning**, only when there is something to warn about: a corner, a train close ahead, the place to stop, or the end of the track.
  The mod sees another train only when it is within some 60 metres, so do not rely on it at speed.

A row of dots on the game's map and radar shows your way along the track. The mod only knows the track that the game has loaded at some
time since you installed it, so on a new computer the way to a far place, its distance and its dots appear once you have been there. Turn the dots off with
**Show your way on the map** in the settings.

## Uncoupling and coupling

**Cars couple by themselves when your train touches them** at no more than 10 km/h (6 mph). The train stops as it does; let go of W or S,
then drive on. Faster than that is a collision. To uncouple, get out and press **U**. Cars you have just uncoupled stay uncoupled until
there has been 1 metre between them. With **Couple by touching** off in the settings, you couple with U too, as described below.

A freight or passenger train with one locomotive can be turned around: bring the locomotive to the other end and drive back.

1. Stop, get out with T, and walk to the coupling between the locomotive and the first car. Press **U** when the prompt appears.
   The cars stay where they are, and so does the locomotive.
2. Press T by the locomotive and drive it around over another track. Come up to the last car slowly: above the speed panel you
   see how far it still is.
3. Touch the cars gently. Or stop at less than 3 metres (10 ft), get out, stand by the coupling and press **U**.
4. Press T and drive on.

### Shunting

You can also split a train between any two cars, and pick up more cars.

- **Split:** stop, get out, stand between two cars and press **U**. The cars behind that point stay there. Cars that stand alone can
  be split the same way.
- **Pick up:** back the last car up to the waiting cars and touch them gently. The distance above the speed panel is that of the last
  car. Or stop within 3 metres (10 ft) and press **U** in the cab. On foot, between the train and the cars, works too.
- New cars always go behind the last car. They cannot be coupled in front of a locomotive that has cars, and two rows of cars
  cannot be coupled without a locomotive.

Your shift goes on while the locomotive waits for you. It is paid when you get out of the whole train, or walk more than 100 metres
away. A train can have 20 cars at most. Metro trains have no locomotive to uncouple; press X to use their other cab.

This works in game version 1.0.2.1 only.

### Cars on side tracks

With **Own track** on, stop near an end of a track for cars, or walk up to it, and a few cars come to wait there. That takes some seconds.
Couple them to your train, or shunt them around. They are taken away once you are 400 metres from them, unless a locomotive has them. The mod
chooses the tracks by itself. In the train menu, **Rail cars**, you can turn that off, or mark tracks of your own with **Mark track**.
**Cars on side tracks** in the settings turns the cars off.

## Where to stop

An arch over the track shows where the front of your train should stop: at the next station with a passenger train, and at each step of a
freight run. On the west dock track, where you push the cars, it shows where the rear of your locomotive should stop, and says **STOP REAR HERE**. It is yellow while you come up to it, green when you are there, and red when you have to back up. The distance is above it. Where you
have to couple, it says **COUPLE HERE** and stands at the end of the cars. **Show where to stop** in the settings turns it off.

## Signals

The cab lists the next signal, how far it is, and whether it is clear, caution or stop. A signal is a signal bridge of the game, or the end of
a passing loop where another train has to go by first. **Track taken: stop** means that a train stands on the track ahead of you, and
**Wait: train passing** that the way out of the loop is not yours yet. The mod never brakes your train. It learns where the signal bridges
are as you drive past them. The lamps on the bridges themselves do not change.

The game's trains wait too while the track ahead of them is taken. **Signals** in the settings turns all of this off.

## The train menu

**F12** opens and closes it. **Controls** at the bottom lists the keys. Use the arrow keys and Enter, or 8, 2, 4, 6 and 5 on the number pad. A row
with **>** opens a page; **Back** or Backspace leaves it. W and S still drive while the menu is open. The last message is written out in full under it.

**Trains**

**Spawn a train.** Stand 5 to 10 metres beside a track. Choose the train with left and right. **Train faces** turns it around.
Then choose **Spawn train here**. On your own track it needs about 21 metres of track behind that spot for each car. On **Speed**, right makes it go by
itself; or get on with T and drive it.

**Delete my train** takes away the closest train you spawned from this menu. The game's own trains are left alone.

**Switches.** They are on the first page. Press Enter on **Switch** before the train gets there. On the map, the green line shows the new way. Right on **Switch**
goes on to the next one further ahead. On foot, walk up to a switch and press **E**. A switch never changes under your train.

A switch that leads from the main line to your own track goes back to the main line once your whole train is clear of it, so that the
game's trains do not follow you. For the next train that has to go in there, set it again. On the way out it sets itself for you.

**Rail cars**

**Remove the rail car in front of me** hides one standing rail car within 30 metres, also after a restart. **Bring back the last
car** undoes that.

**View**

**Map** shows a small map, also while the menu is closed. It is off to begin with. Grey is the game's track, blue is own track, yellow is a
switch, red is where track ends, green is the way ahead, orange is the next switch and pink is a node.

**Show track nodes in the world** draws the nodes around you where they lie. White is the game's own track, yellow its switches, pink is yours.

## Own track

Most yards and sidings are only scenery to the game: trains cannot go there. Own track makes them real. The mod comes with 58
lines of it. Turn on **Own track** in the train menu; it is off each time the game starts. The lines
load as you come near. Rail cars that stand on it are hidden while it is on. Come back to the main line and turn it off before you load a save or quit.

To make your own, place nodes along the middle of the rails, with the page **Own track and nodes**:

1. Start on a track the trains use, a little before the side track leaves it, and follow the side track. **Place a node** saves the
   spot you are at. **Place nodes as I drive** saves one every 5 metres.
2. If it joins another track again, go on for a few nodes on that one.
3. Choose **Turn these nodes into track**. The message says what it is joined to, or why it cannot be track yet.

Up to 100 lines can be track at one time. **One line** turns a single one on or off. They are the `my-track` files in
`.pengvin/data/OffTheRails/`; an update of the mod never changes them.

**Mark track**, on the page **Rail cars**, says what a stretch of track is for: no cars, scenery cars that stay, or cars to couple to. Choose which with left and right, press
Enter where it starts and Enter again where it ends. **Remove a section** undoes it. The freight job collects from tracks in the yard that are marked for cars.

## The track editor

Open the train menu with **F12**, go to **Track editor** and turn on **Edit track**. Close the menu, get out of the train, and look at a
node: the one in the middle of the picture gets a frame.

| Key | What it does |
| --- | --- |
| Enter | Pick the node, or leave it out again. You can pick as many as you like |
| B | Pick all nodes from the last one you picked up to this one |
| L | Pick the whole line |
| Backspace | Pick none |
| G | Drag what you picked by looking around. G again drops it, Backspace puts it back |
| Arrows | Move 10 cm along or across the track. With Shift 1 m, with Ctrl 2 cm |
| Page Up, Page Down | Higher, lower |
| Delete | Delete what you picked |
| Insert | Add a node where you stand: after the one you picked, or the first of a new line if none is picked. With two neighbours picked, fill the gap between them |
| Z, Y | Undo, redo, up to 200 steps. They are gone when you quit the game |
| H | Hide or show the list of keys |

The panel shows how long the line is that you look at, and how long the track between the nodes you picked is. To measure a stretch, pick
only the two nodes at its ends. **Place a node** in the train menu shows the length of the line you are placing.

Changes are saved at once. The track follows two seconds after your last key, with a short hitch, or once no train is on it. Only track
of your own can be changed, not the game's. Before the first change in each game session, a line is copied to `track-backups` in
`.pengvin/data/OffTheRails/`. To go back to it, quit the game and copy the file over the one with the same name.

### Track packs

A pack is one file with lines of track, to share. Pick a node of each line that belongs in it and choose **Save the picked lines
as a pack**. Type a name, press Enter, then type who made it. It is saved in `.pengvin/data/OffTheRails/packs/`.

To use a pack from someone else, put its `.track` file in that folder, choose it on **Pack** with left and right, and press Enter. Its
lines are added to your own. Enter again takes them out; lines you have changed since stay. You can have 199 lines, 100 of them as track
at one time.

A pack is plain text, so you can also write one yourself:

    Off The Rails track pack 1
    name=Port extension
    author=Your name
    line
    -3113.610,2617.740,16.102,0
    -3113.494,2622.788,16.075,0

Each `line` starts a new line of nodes: east, north, height and a last number, about 5 metres apart. A line has to start on track that is
there already, with at least 4 nodes. Heights are about 0.6 m above the rails; 999 as the last number on every node means exactly 1 m.

## Cars and trucks on the rails

1. Stop within 8 metres (26 ft) of a track, roughly in line with it, and press **I**. The vehicle is set down on the rails.
2. Drive as always. The rails steer. S brakes and reverses.
3. Press **I** again to come off, then steer away. A level crossing is the easiest place.

It goes on the game's track, on own track while that is on, and on rails that are only scenery. There it feels for the rails ahead,
at up to about 80 km/h (50 mph). Where they part, press **A** or **D** well before that place to choose.
When you come off, the way you drove over scenery rails is saved as a line of nodes. Turn **Own track** off and on
to make it track. Come off before you quit, or those nodes are lost. The setting **Hi-rail: save nodes on scenery rails** turns this off.

Boats, aircraft and two-wheelers cannot go on. **Watch out for trains:** they do not know you are there, and the gates do not close for you.

## The job

You earn $60 for each minute the train is moving, and $15 for each passenger who gets on and again when
they get off. It adds up on the speed panel and goes into your wallet in one payment when you get out of the
train. You are still paid if the train derails, if you die, or if you leave the train some other way, but not if
you quit the game before getting out.

To pick up passengers, stop at a platform and stay
stopped until the message says what you earned. If nobody is there, the mod names the station or tells you how far the
closest one is, and keeps looking while you stand. Everyone on the platform beside the train gets on, also those level with
the engine or a little past either end. How many wait there at least depends on the station:

| Station | Waiting, at least | Of those on board, get off |
| --- | --- | --- |
| Vice City Central, the airport stations, Manatees Stadium | 7 to 10 | 60% |
| Other city stations | 4 to 7 | half |
| Country stations | 1 to 3 | 30% |

If fewer are waiting than that, VISE brings more to the platform, which takes a few seconds. They look like people you
have passed on the way. Turn this off with **Busy platforms** in the settings, and only people who are already there get on.

The train holds 40 passengers. A stop counts once you are 250 metres from the last one where people got on. Trains without
passenger cars earn only the pay by the minute.

Passengers sit in the carriage if the game has a seat for them inside it, and stand in the aisle if not. At the first
stop the mod still has to find out which seats are inside, so someone may be outside for a few seconds. Anyone
still walking to a door when you leave stays behind.

The pay can be changed, or the job turned off, in the settings.

All four headlights stay on while you drive. Trains have no radio: the game does not give them one.

## The freight job

The whole run has worked once in the game, in the version before this one. Press **J** to start a run, and J twice to end it early. Turn on **Own track** in the
train menu first, because the yard and the dock are on it. What to do next shows at the top of the screen, how far it is in the cab, and an icon on the map marks the place.

1. Bring a freight locomotive without cars to the yard. Stop at the arch, about 40 metres before the marker on the map. The cars appear there
   once your locomotive stands still. Touch them gently, or couple to them with U.
2. Take them to the passing loop before the cargo dock and stop. Uncouple, run around them on the other track, and couple at the south end.
3. Push them onto the west dock track, beside the shelter and before the road. Stop with the rear of the locomotive at the arch, and uncouple.
4. Couple to the cars on the east dock track, take them to the receiving track in the yard and uncouple.

You earn $150 for each car, $50 for each gentle coupling, and $400 if the run takes less than 40 minutes from the first coupling. That
comes on top of the pay by the minute, and goes into your wallet when your shift ends.

If you marked a track in the yard for cars, with **Mark track** in the train menu, the job uses that one.

## Corners

The speed panel says **CORNER AHEAD** with a speed when you come up to a sharp corner too fast, and **TOO FAST FOR THIS
CORNER** when you are in it. The mod knows about 40 sharp corners from recorded drives, so it may not warn about every one.

**Derail in fast corners (being tested)** in the settings takes the train off the rails when you go far too fast through a
corner. It is off to begin with, because it is new and may freeze the game. The mod wrecks the engine of the front car,
which should make the game take the train off the rails by itself. If the train stays on, the engine is repaired.

If the train comes off the rails, press T to get out. If the panel says BLOCKED, something is in the way or stuck
against the train; the message says which car when it is a vehicle.

## Stations

A train icon marks each of the 25 stations on the map and the radar, with its name. You can turn them off with
**Show stations on the map** in the settings. If the icons do not appear, `.pengvin/logs/vise.log` says why, on
the lines with `off_the_rails`.

## Crossings

The gates come down before your train gets there, about 18 seconds ahead at speed, and go up again behind it. The game
only does this for trains it drives, so the mod closes them for yours and locks them until the last car is past. A
bell rings and the red lamps at each gate take turns from the moment it starts to close (**Crossing warning lights** in the settings); the bell gets louder as you get closer. When one of the game's own trains is at the crossing too, the game rings its own bell there and the mod's stays silent. If you stand still before a crossing for more than about 12 seconds, for
example at a platform, they go up until you leave. A gate that a vehicle has broken stays as it is.
Drivers stop before a closed gate, also when your train is still far away, and a gate waits a few seconds for a vehicle that is under it. You can turn this off with **Close the crossing gates** in the settings.

While your train passes, drivers who would run into it are made to brake, and wait until the last car is past.
The mod works out where the train is going from the curve it is in, so now and then a driver may stop for no
clear reason. Cars already on the track are left to drive off it. You can turn this off with **Stop
traffic for the train** in the settings.

At about one crossing in five something goes wrong: a car stops on the track, or a driver ignores the gates. Brake when the
message appears. If you stop in time, the driver moves off after a few seconds and you earn $100. Set how often with **Trouble at
crossings** in the settings; 0 turns it off.

The volume of the bell and the lights are in the settings, under **Crossing bells (volume)** and **Crossing warning
lights**. The bell is the mod's own sound, so the game's volume settings do not change it.

## If something goes wrong

See **Report a bug** above. The log, `.pengvin/logs/OffTheRails.log` in your mods folder, says whether a train was found, which
model it was, whether it has a driver, how you were seated and whether the train followed the speed it was given,
what happened at each stop, what was paid, which traffic was stopped, and how hard the corners pushed.

## Credits

Created by Amelia, with AI assistance.

The code is under the MIT licence, in `LICENSE`.

Uses VISE by letilav0 (MIT licence, in `LICENSE-VISE-MIT.txt`) and the PengVIn launcher. This is a fan project. It is not made or
approved by the makers of the game, and contains none of the game's files.
