# Leonida: Off The Rails (beta)

Drive the trains of Leonida! Take a job or a timetable, or spawn your own train, pick up passengers for pay, uncouple and run around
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

**Worked in the game**, on one computer:

- driving, the cabs, stops, crossing gates, the metro, and pay into your wallet when you hop out,
- **career mode**, with own track and the timetable on from the start, the driver's office and its uniforms,
- **timetable trains**, running by themselves and driven by the player, with the game's own trains off meanwhile,
- **freight jobs** with **J**, delivered and paid, and jobs from cars on side tracks,
- uncoupling and coupling with U or by touching, and cars that wait on side tracks,
- trains and cars that stay where you left them, also after the game was started again,
- **Out of service** (O), own track with its switches, the track editor, and spawning and deleting trains,
- cars and trucks on the rails, and cars that wait at closed gates,
- signals, speed limits, the lamps at crossings and the page **Your seat**, and
- **Place objects**, **Florida time and weather**, and a raised drawbridge shown in the cab.

**Changed after the last drive, tested outside the game only:**

- **A single locomotive that you left somewhere** should always come back when you return to it. In the last test one did not, in a busy place.

**Not tried in the game yet, or not checked closely:**

- Driving trains in sandbox mode, and the 8 saves. The game makes, couples and uncouples those cars, so save first.
- Coupling a locomotive to the metro. Save first.
- Track laid by another tool, with a node every metre.
- Crossings that close only when they are on your way, and parked rail cars that are gone from any distance.
- The track crossing by the drawbridges near Balsero Railyard, which your train goes straight over.
- **Drawbridges.** The cab says that one is up only from about 330 ft (100 m). Watch for raised bridges yourself, above all when going fast.
- The train menu on a controller: hold the right stick's click and press D-pad left.

**Known:** now and then a freight job ends as you arrive, because a road crosses that side track and there is no room for the cars. Press **J** for another one.

If the game crashes or something looks wrong, please send `OffTheRails.log`. Its last lines tell which part it was.

Please also try these:

- The whole mod together, on a computer other than ours.
- Switches on the main line: they should close again once your whole train is clear, so that the game's trains do not follow you.
- Whether the destination, the distance and the next switch in the cab are right, and whether the dots on the map follow the track.
- Own track in every yard, and rail cars that should be hidden from far away.
- Whether the stop marker is hidden by trees, bridges and trains in front of it.
- Cars and trucks on steep rails.

Known problems:

- Turn **Own track** off before you load a save or quit the game.
- Do not delete a train with another mod's menu or object editor, the game may freeze. For a train you spawned here, use
  **Delete my train** in the train menu.
- Trains hardly ever derail in corners. The setting for it is off, because it may freeze the game.
- The bell at crossings may be the mod's own and not the game's.
- After a car hits the end of the rails hard, it may lean until you take it off.
- The controller has no button for E or for the track editor's own keys. The next switch can be changed from the train menu.

## Report a bug

Copy `.pengvin/logs/OffTheRails.log` from your mods folder **before you start the game again**. Then report it at
https://github.com/ameliaslogisticalsolutions-cmyk/OffTheRails/issues and attach that log. Everyone can read reports there. Please include:

1. The version, **0.7.0 beta**, and your Linux system.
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
| Take over / stop and hand back | T | Y + D-pad left |
| Power | W | Right trigger |
| Brake, then reverse | S | Left trigger |
| Emergency brake | Space | Right shoulder |
| Whistle, or the horn in a metro (hold it) | G | Left stick click |
| Change to the cab at the other end, while stopped | X | Y + D-pad right |
| Uncouple or couple cars | U | Right stick click + D-pad down |
| Go on or off the rails, in a car or truck | I | Right stick click + D-pad up |
| Start or end a freight run | J | Right stick click + D-pad right |
| Take a passenger train out of service, or back into it | O | In the train menu |
| Train menu, with a page for all the controls | F12 | Right stick click + D-pad left |
| In the train menu: move, choose, go back | Arrow keys, Enter, Backspace | D-pad, A, B |
| Change the next switch from the cab, or the one you stand next to | E | |
| Move your seat, or change how you sit | F12, then **Your seat** | the train menu, then **Your seat** |

For two controller buttons with a + between them, hold the first one, then press the second. While the train menu is open, the D-pad,
A and B are the menu's and the game does not get them; the sticks, triggers and shoulder buttons still work, so you can go on driving.
B on the first page closes the menu.

You start in the game's own driver seat. If that puts you somewhere odd, such as the middle of the
engine, or too low to see out of the window, open the train menu while you drive and choose **Your seat**.
There you move it higher or lower, forward or back, and left or right with the left and right arrow keys, and
turn it around. The first time you do, the mod's own seat, which can be moved, takes the place of the game's.
**Seat** changes between the two, and **Put the seat back** undoes your moves. The mod remembers it all.
To ride standing where you are instead, turn off **Sit in the train** in the settings.

Forwards is always the way the driver looks, also in a cab at the other end of the train.

Pressing T while driving stops the train and holds it for 10 seconds. From the cab you are put down
beside the train, on the side you got on, so stop at a platform or on level ground, not on a bridge. Do this
before you turn the mod off, or you may stay fixed to the seat.
To change direction, stop, let go, then press again. W, S, Space and G only control the train while
you drive. The mod lets go of the train if it gets more than 120 metres away from you.

Top speed, top speed in reverse, power, brakes, reach and km/h or mph are in **Pause > Settings > PengVIn > Mods**, where
the T, U, I, J and F12 keys and their controller buttons can be changed too.

## Florida time and weather

Turn on **Florida time and weather** in the settings and the game follows the time and weather in Miami right now, also when you are
not on a train. It is off until you turn it on.

- **Time:** a day in the game then lasts 24 hours, as outside. The date in the game stays as it is. If you sleep, the clock goes back to
  Florida's time. Rush hours on the passenger job follow it too.
- **Weather:** the newest report from Miami's airport, looked up every 10 minutes. The airport usually makes one an hour, and more when the
  weather changes.
- **Missions and cutscenes** keep their own time and weather. Florida's come back a few seconds later.
- **Internet:** the weather comes from aviationweather.gov, a service of the US government. The mod only asks for Miami's report and sends
  nothing about you or your game, but like any website it sees your internet address. The launcher starts the program `curl` for
  this, which has to be installed. While the setting is off, nothing is looked up.
- **Without a connection** the time still follows Florida, and after 3 hours without a new report the game goes back to its own weather.

When you turn it off, the game's own weather and the normal length of a day come back. The clock goes on from where it is. Save before you
first try it.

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
away. A train can have 20 cars at most. Metro cars stay together; press X to use their other cab.

### A locomotive for the metro

This is new and has not been tried in the game yet, so save first.

1. Drive the metro to where you want it, stop and get out with T. Beside it, press **U** to park it. It waits there without a time limit.
2. Bring a locomotive, freight or passenger, and touch either end of the metro gently, as with other cars.
3. Drive on. To take the locomotive off again, press **U** between it and the metro. Press T beside the metro to drive it by itself.

This works in game version 1.0.2.1 only.

### Cars on side tracks

With **Own track** on, stop near an end of a track for cars, or walk up to it, and a few cars come to wait there. That takes some seconds.
Couple them to your train, or shunt them around. Those you never touched are taken away once you are 400 metres from them; those you
moved stay where you leave them (see [Saved trains and cars](#saved-trains-and-cars)). The mod
chooses the tracks by itself. In the train menu, **Rail cars**, you can turn that off, or mark tracks of your own with **Mark track**.
**Cars on side tracks** in the settings turns the cars off.

## Saved trains and cars

With **Own track** on, the mod remembers:

- every train you spawned, and what you coupled to it or left behind,
- cars you uncoupled or shunted, and
- the train you are driving. One of the game's own trains drives off again after you hand it back, but the cars you took off it stay.

More than 400 metres away they are taken out of the game and only their places are kept. They come back when you are next to them, with
Own track on. A long or mixed train comes back in pieces, starting with its last car, and a message tells you where to go. They are still there the next time
you play: turn on Own track and go to where you left them.

**Saves.** In the train menu, open **Trains**, then **Saved trains**. Choose one of 8 saves with left and right.

- **Save my trains and cars here** writes down where everything stands. Over an older save it asks you to press Enter again.
- **Load this save** takes away what is there now and puts the saved trains in its place. Get out of your train first. The message says
  how far the closest one is.
- **Take all my trains and cars away** clears the track.

Before a load or a clear, what you had goes to **Before the last load**, to the left of save 1, so you can go back one step.

The saves are text files in `.pengvin/data/OffTheRails/trains/`. The game's own saves are not touched, so loading a game save does not change them.

Good to know:

- Cars can stand up to a few metres from where they were. A locomotive that faced its own cars comes back facing away from them.
- Cars of a freight run are not remembered during the run, and neither is the train they are in.
- A train that left the track is not remembered.
- If something cannot come back after 3 tries, it is still remembered. Go 400 metres away and come back to try again.
- **Delete my train** also makes the mod forget the train.
- **Remember trains and cars** in the settings turns all of this off. The files stay.

## Where to stop

A round sign on a pole shows where the front of your train should stop: at the next station with a passenger train, and at each step of a
freight run. On the west dock track, where you push the cars, it shows where the rear of your locomotive should stop, and says **STOP REAR HERE**. It is yellow while you come up to it, green when you are there, and red when you have to back up. The distance is above it. Where you
have to couple, it says **COUPLE HERE** and stands at the end of the cars. **Show where to stop** in the settings turns it off.
It is hidden by what stands in front of it, with its label; the display still tells how far it is.

## Signals

The cab lists the next signal, how far it is, and whether it is clear, caution or stop. A signal is a signal bridge of the game, or the end of
a passing loop where another train has to go by first. **Track taken: stop** means that a train stands on the track ahead of you, and
**Wait: train passing** that the way out of the loop is not yours yet. The mod never brakes your train. It learns where the signal bridges
are as you drive past them. The lamps on the bridges themselves do not change.

The game's trains wait too while the track ahead of them is taken. **Signals** in the settings turns all of this off.

## The train menu

**F12** opens and closes it. **Controls** at the bottom lists the keys. Use the arrow keys and Enter, or 8, 2, 4, 6 and 5 on the number pad. A row
with **>** opens a page; **Back** or Backspace leaves it. W and S still drive while the menu is open. The last message is written out in full under it.

### Career and sandbox

**Mode**, the last row of the first page, changes between the two with left and right. It is also in the settings, as **Sandbox mode**, and is kept when you quit.

| | Career | Sandbox |
|---|---|---|
| Your trains | come with a freight job or a timetable from the driver's office | you spawn them yourself, any kind, on the page **Trains** |
| Own track | on from the start | on from the start |
| Timetable trains | on from the start | off until you turn them on |

A few seconds after the game starts, or when you change the mode, these are set for you. You can still turn each of them on or off afterwards. If the game ends
within a minute of that, own track and the timetable stay off the next time, so you can always get back in.

**Trains**

**Spawn a train**, in sandbox. Stand 5 to 10 metres beside a track. Choose the train with left and right. **Train faces** turns it around.
Then choose **Spawn train here**. On your own track it needs about 21 metres of track behind that spot for each car. On **Speed**, right makes it go by
itself; or get on with T and drive it.

**Delete my train** takes away the closest train you spawned from this menu. The game's own trains are left alone.

**Switches.** They are on the first page. Press Enter on **Switch** before the train gets there. On the map, the green line shows the new way. Right on **Switch**
goes on to the next one further ahead. On foot, walk up to a switch and press **E**. A switch never changes under your train.

A switch that leads from the main line to your own track goes back to the main line once your whole train is clear of it, so that the
game's trains do not follow you. For the next train that has to go in there, set it again. On the way out it sets itself for you.

**Rail cars**

While **Own track** is on, the game's parked rail cars within about 200 to 500 metres of it are hidden, and they come back when you turn it off.
Flat cars and open boxcars that nobody has met yet go when you come close, together with what is on them. Your own trains and the cars you shunted stay.
To keep the scenery cars somewhere, mark that track as **keep scenery cars**.

**Remove the rail car in front of me** hides one standing rail car within 30 metres, also after a restart. **Bring back the last
car** undoes that.

**View**

**Map** shows a small map, also while the menu is closed. It is off to begin with. Grey is the game's track, blue is own track, yellow is a
switch, red is where track ends, green is the way ahead, orange is the next switch and pink is a node.

**Show track nodes in the world** draws the nodes around you where they lie. White is the game's own track, yellow its switches, pink is yours.

## Timetable trains

**Timetable trains**, on the page **Trains**, lets trains of the mod's own run on the main lines, with stops at the stations. They need **Own track** and
the setting **Signals** on. The closest ones appear about half a mile away and go again when they are far off. Turn it off before you load a save or quit.

### Which trains run on the main lines

Most are an AMLOCO locomotive with three cars. The others have more cars or fewer, and some passenger cars come behind a freight locomotive. You only see
trains that your rank may drive, so there are more kinds after each promotion. Which one you get is chosen at random, and the list at the office shows it.

The mod puts these trains together out of your sight, by uncoupling and coupling cars. If a step does not work, all trains have the usual three cars until you
restart the game. A longer train that you ordered while you were more than half a mile from the yard may come with the usual three cars.

### Driving a timetable

You need **Own track**, the signals and **Timetable trains** on (train menu, **Trains**).

1. At the driver's office, go to the row **Timetable**. A list beside the menu shows every timetable, and for the chosen one the kind of service, its route,
   the train that comes for it, where to collect it, how long a round takes and what it pays. The next freight job is in the list too. Choose with left and
   right, and press Enter.
   - **Main railway:** the train comes to Balsero Railyard and stops on the receiving track. To use another track, mark it as **depot track** with **Mark track**,
     on the page **Rail cars**. A marked track comes first. It has to be longer than the train, about 25 metres for each car, and a train has to get there from its line without
     turning round.
   - **Metro and airport line:** the train runs on as always, and you take over from its driver at Airport Central. The city line hands over at Downtown and the
     downtown loop at Downtown North, their stations closest to it. The train waits there about two and a half minutes longer than usual, and comes round again
     if you miss it.
2. Yellow icons on the map show your train as it moves, and where to collect it.
3. Get in and drive. The timetable starts when you leave your first station, and ends when you are back there. The mod tells you at each stop how late you are and what comes next.
   Up to a minute late is on time. A station you pass without stopping counts as late.

At the end you get XP, more for each station on time. **Get out, and a driver takes your train on** along its line, from right where you left it.
Stay in if you would rather go on driving. To give a train back earlier, choose your timetable again at the office. If it stands in the yard, the driver takes it
back to its line first. A train that you coupled other cars to, or that has no way to its line from there, stays yours.

**A raised drawbridge does not make you late.** The time you lose while you wait for it does not count, as long as you go on once it is down.

**The game's own trains are off while Timetable trains run**, and come back when you turn them or Own track off. Before, both ran on the same tracks, which made
trains come in close pairs. If the mod sees that this takes your own train or one of its trains away, it leaves the game's trains on from then on.
Trains of the timetable stay at least 250 yards behind you, and all trains keep to the speed limits.

## Own track

Most yards and sidings are only scenery to the game: trains cannot go there. Own track makes them real. The mod comes with 76
lines of it, and an update adds new ones to the lines you have. **Own track** in the train menu is on from the start, and you can turn it off there. The lines
load as you come near. Rail cars that stand on it are hidden while it is on. Come back to the main line and turn it off before you load a save or quit.
Trains and cars you left on it are put away first, and come back when you turn it on again.

To make your own, place nodes along the middle of the rails, with the page **Own track and nodes**:

1. Start on a track the trains use, a little before the side track leaves it, and follow the side track. **Place a node** saves the
   spot you are at. **Place nodes as I drive** saves one every 5 metres.
2. If it joins another track again, go on for a few nodes on that one.
3. Choose **Turn these nodes into track**. The message says what it is joined to, or why it cannot be track yet.

**Track laid by another tool:** a `my-track` file whose first line is `# laid track` or `# every node`. With `# every node` it is used as it is, a point for every metre, with its dips and bumps. While
**Own track** is on, a new one becomes track within a few seconds, and a changed one once your trains are off it. How a train rides over it has not been tried in the game.

Up to 100 lines can be track at one time. **One line** turns a single one on or off. They are the `my-track` files in
`.pengvin/data/OffTheRails/`; an update of the mod never changes them.

**Mark track**, on the page **Rail cars**, says what a stretch of track is for: no cars, scenery cars that stay, cars to couple to, depot track for trains of the timetable, or locomotive track, where the locomotive for a freight job waits. Choose which with left and right, press
Enter where it starts and Enter again where it ends. **Remove a section** undoes it. The freight job collects from tracks at Balsero Railyard that are marked for cars.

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

## Placing objects

Open the menu with F12 on foot and choose **Place objects**. You fly a free camera, and your character waits where they stand. The camera goes up to 300 m away from them.

- **Tab** opens the list of about 4,800 objects. The first kind has what suits a station. Type to search, choose with the arrows, take one with Enter. "not here" means the game does not know that one in this part of the map.
- The object goes where you look, onto the ground, a wall or another object. **Click** puts it down. Click an object you placed to pick it up again.
- **Wheel** turns it (Shift: fine), Ctrl + wheel tilts it, Alt + wheel rolls it. **Page Up, Page Down** change its height.
- After you put it down it stays chosen, and the **arrows** move it 10 cm at a time (Shift: 1 m, Ctrl: 2 cm). **G** puts it on the ground, **N** upright, **X** copies it, **Delete** deletes it, right click lets go.
- **V** takes the kind of a loose object of the game's own that you look at, so you can place more of it. The game's own things can't be moved.
- **Z** undoes, **Y** does it again. **W A S D, E, Q** fly, Shift fast, Alt slow. **Esc** or F12 leaves.
- Controller: sticks and triggers fly, **A** picks up and puts down, **Y** list, **X** copy, **LB, RB** turn, D-pad height and sideways, View deletes, Menu undoes, a click of the left stick takes the game's own kind, **B** lets go or leaves.

What you place is saved by itself in `objects/my-objects.csv` in the mod's data folder, and stands there again the next time you play. The objects near you are there, up to 250 at a time. VISE makes them, so it has to be on.

## Cars and trucks on the rails

1. Stop within 8 metres (26 ft) of a track, roughly in line with it, and press **I**. The vehicle is set down on the rails.
2. Drive as always. The rails steer. S brakes and reverses.
3. Press **I** again to come off, then steer away. A level crossing is the easiest place.

It goes on the game's track, on own track while that is on, and on rails that are only scenery. There it feels for the rails ahead,
at up to about 80 km/h (50 mph). Where they part, press **A** or **D** well before that place to choose.
When you come off, the way you drove over scenery rails is saved as a line of nodes. Turn **Own track** off and on
to make it track. Come off before you quit, or those nodes are lost. The setting **Hi-rail: save nodes on scenery rails** turns this off.

Boats, aircraft and two-wheelers cannot go on. **Watch out for trains:** they do not know you are there, and the gates do not close for you.

## Ranks and the driver's office

You earn XP for driving, and with it a higher rank. Each rank unlocks more trains.

| Rank | From | Pay | Unlocks |
| --- | --- | --- | --- |
| Trainee | the start | 70% | Metro and airport shuttles |
| Driver | 400 XP | 85% | Amloco with up to 5 cars |
| Freight Driver | 1,200 XP | 100% | Freight up to 5 cars, freight runs |
| Senior Driver | 3,000 XP | 115% | Amloco with up to 10 cars |
| Heavy Freight Driver | 6,000 XP | 130% | Freight up to 11 cars |
| Express Driver | 10,000 XP | 150% | The longest Amloco trains |
| Master Driver | 16,000 XP | 175% | The longest freight trains |
| Chief Driver | 25,000 XP | 200% | The special train |

You get 20 XP for each kilometre within the speed limit, 25 for a station stop, 15 more for stopping at the marker, 1 for each passenger who
gets on or off, 1 for every $5 of freight pay before the rank counts, and 20 for braking in time at a crossing.

**Pay goes by rank**, with passengers and freight, as in the table. 100% is the pay in the settings. Only the $100 for braking in time at a
crossing is the same for everyone. With **Ranks and driver's office** off, everyone gets 100%.

The number of cars only counts when you spawn a train. A train that is on the track already needs the rank for its locomotive: any for the
metro, Driver for Amloco and Freight Driver for freight.

**To have every train at once**, turn off **Unlock trains by rank** in the settings. You still earn XP. **XP speed** makes it go faster or slower.

The **driver's office** is at Balsero Railyard, the big yard north of the airport, with an icon on the map. Stand there and press **E**, or open it in the train menu.
There you choose your timetable and your uniform. To have it somewhere else, stand there and choose **Move the office here**.

**To use your own shift uniform:** put the clothes on, from any clothing store or your wardrobe, go to the office and choose **Save my clothes as
uniform**. From then on **shift uniform** puts them on, also after you restart the game. Jason and Lucia each have their own. Until you save one, it
is a train driver's uniform. **Hi-vis vest** puts the vest that no store sells over what you wear, so you can save it as part of
your shift uniform. **Track worker** is the work clothes of one of the game's own workers: a construction worker's for Jason and a sanitation
worker's for Lucia. Your hair and beard stay as they are.

Your own clothes come back when you choose **your own clothes** in the same session. If you save and quit in uniform and it is still on the next time,
change at a wardrobe. Your rank is in `driver.txt` in `.pengvin/data/OffTheRails/`. It does not go back when you load an older save.

## The job

You earn $60 for each minute the train is moving, and $15 for each passenger who gets on and again when
they get off. It adds up on the speed panel and goes into your wallet in one payment when you get out of the
train. You are still paid if the train derails, if you die, or if you leave the train some other way, but not if
you quit the game before getting out.

To pick up passengers, stop at a platform where the marker shows. The doors stay closed if you stop more than 15 metres (50 ft) from it.
The panel then counts down: a stop lasts at least 20 seconds, and until everyone is on board. When it says **Ready to depart**, the marker
goes away and you are paid for the stop. **Time at a station** in the settings changes the 20 seconds; 0 only waits for the passengers.

- **Leaving too early:** the stop pays nothing. You can still move up to 10 metres, such as to get to the marker.
- **Right at the marker:** $25 extra when it is green.
- **Longer trips:** each kilometre someone has ridden adds 20% to what they pay when they get off.

### Out of service

When you want to end your shift, press **O** while you drive, or choose **Out of service** in the train menu.

1. At the next station everyone gets off and pays as usual, and nobody gets on. If you are at a station already, they get off there.
2. The train then runs empty. The marker no longer shows at stations, and the cab and the map show the way to the depot instead: Balsero Railyard,
   the big yard north of the airport. You are still paid for the time.
3. In the depot, stop on any free track and get out. The next train you drive is in service again. So is this one.

Press O again to go back into service at any time. The metro's own tracks are not joined to Balsero Railyard as far as the mod knows, so there the cab says
**no known way**. You can end your shift anywhere then.

What pulls the passenger cars does not matter: a freight locomotive with the cars of a passenger train counts too, and so does a locomotive with a metro.
The marker brings the passenger cars to the middle of the platform, not the locomotive. If nobody is there, the mod names the station or tells you how far the
closest one is, and keeps looking while you stand. Everyone on the platform beside the train gets on, also those level with
the engine or a little past either end. How many wait there at least depends on the station:

| Station | Waiting, at least | In the morning rush | In the afternoon rush |
| --- | --- | --- | --- |
| Vice City Central, the airport stations, Manatees Stadium | 9 to 14 | 13 to 20 | 20 |
| Other city stations | 6 to 10 | 8 to 14 | 15 to 20 |
| Port Gellhorn | 6 to 10 | 15 to 20 | 7 to 12 |
| Other towns | 3 to 6 | 8 to 15 | 4 to 7 |

The rush hours follow the game's clock: 7 to 9 in the morning and 4 to 6:30 in the afternoon, and they build up and fade over an hour or so.
Fewer people travel at night. Everyone wants to go to the city or to a town, and gets off at one of the stations there. In the morning most go from
the towns to the city, and in the afternoon most go from the city back to the towns. **Rush hours** in the settings turns this off.

If fewer are waiting than that, VISE brings more to the platform, which takes a few seconds. They look like people you
have passed on the way. Turn this off with **Busy platforms** in the settings, and only people who are already there get on.

The train holds 48 passengers. A stop counts once you are 250 metres from the last one where people got on. Trains without
passenger cars earn only the pay by the minute.

Passengers sit in the carriage if the game has a seat for them inside it, and stand in the aisle if not. At the first
stop the mod still has to find out which seats are inside, so someone may be outside for a few seconds. Anyone
still walking to a door when you leave stays behind.

The pay can be changed, or the job turned off, in the settings.

All four headlights stay on while you drive. Trains have no radio: the game does not give them one.

## Freight jobs

There is a different freight service each time. The driver's office shows the one that is offered now, and **J** starts it. J twice ends it early.
You need the rank Freight Driver, with **Paid job** and **Own track** on. What to do next shows at the top of the screen, and an icon on the map marks the place.

**A locomotive comes with each job.** If you have none beside you, one waits for you. The map and the line at the top of the screen show where: on a
free track marked as **locomotive track** (**Mark track**, on the page **Rail cars**), or at Balsero Railyard or the cargo dock if you have marked none. It appears once you are within about 55 m. The cars come
after you have got in. If you lose it during the job, another one comes. After the job you can leave it anywhere or use it for the next one. It is
taken away once you are 400 m from it. A stock move that drives by itself, and a job you start by coupling to waiting cars, need no other locomotive.

- **Freight:** collect two to four cars on a side track, at Balsero Railyard or at the cargo dock, and take them to another place. Bring the
  locomotive without cars and stop at the marker, about 40 metres before the place. The cars come once your locomotive stands still. Couple to them, take
  them to the track you are told, stop and uncouple. Urgent freight has less time and a bigger bonus, special freight pays more.
- **Stock move:** now and then, new stock has come to the cargo dock and has to go to Balsero Railyard. New AMLOCO cars need a locomotive. A new
  metro can be driven, or pulled by a locomotive. A new freight locomotive or a new AMLOCO train you drive yourself. Stop on the receiving track and
  wait a moment.
- **Container run:** the run to the cargo dock and back, below.

The pay goes by the number of cars, the distance and your rank. The time for the bonus starts once you have the cars.

**Cars that wait on a side track** give you a job of their own as soon as you couple a locomotive to them, if you have none and no timetable. Cars
you uncoupled yourself do not. **Jobs for cars on side tracks** in the settings turns this off.

Most side tracks have only one way out, so it can help to push cars in, with the locomotive on the side of the switch.

### The container run

Press **J** to start a run, and J twice to end it early. It needs **Own track** in the
train menu, because Balsero Railyard and the dock are on it. What to do next shows at the top of the screen, how far it is in the cab, and an icon on the map marks the place.

1. Bring a freight locomotive without cars to Balsero Railyard. Stop at the marker, about 40 metres before the marker on the map. The cars appear there
   once your locomotive stands still. Touch them gently, or couple to them with U.
2. Take them to the passing loop before the cargo dock and stop. Uncouple, run around them on the other track, and couple at the south end.
3. Push them onto the west dock track, beside the shelter and before the road. Stop with the rear of the locomotive at the marker, and uncouple.
4. Couple to the cars on the east dock track, take them to the receiving track at Balsero Railyard and uncouple.

You earn $150 for each car, $50 for each gentle coupling, and $400 if the run takes less than 40 minutes from the first coupling. That
comes on top of the pay by the minute, and goes into your wallet when your shift ends.

If you marked a track at Balsero Railyard for cars, with **Mark track** in the train menu, the job uses that one.

## Speed limits

The cab shows the speed limit where you are, and the next one with its distance. It tells you in time when to slow down for a lower one.
A higher limit counts once your last car has passed the place too.

- The limits follow the curves of the track: the tighter the curve, the lower the limit, in steps of 5 mph or 10 km/h.
- The most is 80 mph (130 km/h) on the game's lines. A faster stretch that would last less than about a minute and a half gets the lower limit
  beside it, so limits do not go up and down all the time.
- In yards and on sidings it is 15 mph (25 km/h). That is all of your own track, except a stretch of more than 700 m without a switch that has
  at most one other track beside it: 45 mph (70 km/h).
- The mod never brakes for you. About 5 mph (8 km/h) or more over the limit, the time you drive is not paid. Fares and freight are.

There is no limit shown where the mod does not know the track yet. **Speed limits** in the settings turns all of this off.

## Corners

Without a speed limit, the speed panel says **CORNER AHEAD** with a speed when you come up to a sharp corner too fast. It always says **TOO FAST FOR THIS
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

The gates come down before your train gets there, about 18 seconds ahead at speed, and go up again behind it. Only the crossings on your way close, as the switches are set now: one beside a track you do not take stays open. When you change a switch, the gates of the new way come down, and those of the old way go up again after a moment. The game
only does this for trains it drives, so the mod closes them for yours and locks them until the last car is past. A
bell rings and the red lamps at each gate take turns from the moment it starts to close (**Crossing warning lights** in the settings); you hear the bell from where it is, left or right of the camera, and louder as you get closer. When one of the game's own trains is at the crossing too, the game rings its own bell there and the mod's stays silent. The lamps face the road, so from the cab you mostly see their light on the pole and the road. If you stand still before a crossing for more than about 12 seconds, for
example at a platform, they go up until you leave. A gate that a vehicle has broken stays as it is.
Drivers stop before a closed gate, long trucks included, also when your train is still far away. Far off the game moves cars without a driver; those are held in place until the gate opens. A gate waits a few seconds for a vehicle that is under it. Someone who is too close to stop when the arm starts to come down still drives across. Vehicles that belong to a mission are left alone. You can turn this off with **Close the crossing gates** in the settings.

While your train passes, drivers who would run into it are made to brake, and wait until the last car is past.
The mod works out where the train is going from the curve it is in, so now and then a driver may stop for no
clear reason. Cars already on the track are left to drive off it. You can turn this off with **Stop
traffic for the train** in the settings.

At up to one crossing in five a car that is still crossing as the gates come down gets stuck on the track. Brake when the
message appears. If you stop in time, the driver moves off after a few seconds and you earn $100. Set how often with **Trouble at
crossings** in the settings; 0 turns it off.

The volume of the bell and the lights are in the settings, under **Crossing bells (volume)** and **Crossing warning
lights**. The bell is the mod's own sound, so the game's volume settings do not change it. It is silent while the game is paused.

## If something goes wrong

See **Report a bug** above. The log, `.pengvin/logs/OffTheRails.log` in your mods folder, says whether a train was found, which
model it was, whether it has a driver, how you were seated and whether the train followed the speed it was given,
what happened at each stop, what was paid, which traffic was stopped, and how hard the corners pushed.

## Credits

Created by Amelia, with AI assistance.

The code is under the MIT licence, in `LICENSE`.

The list of objects comes from Kerosene (MIT licence, in `LICENSE-KEROSENE-MIT.txt`).

Uses VISE by letilav0 (MIT licence, in `LICENSE-VISE-MIT.txt`) and the PengVIn launcher. This is a fan project. It is not made or
approved by the makers of the game, and contains none of the game's files.
