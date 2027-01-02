> Exported copy of a private claude.ai report, written 2027-01-01; a PROPOSAL, largely superseded by the scope document (GAME_SCOPE.md) where they differ. Pictures and charts are not included. Figures are as reported then; newer state: mobile/docs/OPTIMISATION_PROGRESS.md.

# Career game plan

2027-01-01 · owner

You drive one F1 career from rookie to veteran, through cars that change every season or two. Results decide which team wants you next.

## The career

_[chart: career loop · one season — not exported; raw data in mobile/docs/lab]_

You are judged against what your car can do, so eighth place in a backmarker can count for more than third in a top car.

- **Reputation** is what other teams see. It decides the offers you get at the end of a season.
- **Trust** is what your own team thinks of you. Following orders, finishing races and giving good feedback in practice raise it.
- **Team strength** moves every season. Your results push your team’s car up or down a little, and rule changes can shuffle everyone.
- **Team orders** are short radio calls: hold position, let your teammate by, save the tyres. You may ignore them. It costs trust, unless it pays off.

## Seasons and races

Ten seasons of 4 to 8 races make about 60 race weekends, or roughly 44 hours of play at 15 laps a race.

| Part of a weekend | Length | Notes |
|---|---|---|
| Practice | about 10 min | Can be skipped, but then the team knows less about your tyres |
| Qualifying | about 6 min | Out lap, then two or three fast laps |
| Race | about 23 min | 15 laps at 90 seconds each |
| Menus and radio | about 5 min | Setup, strategy, results |

- **Race length:** set by time, not one lap count for every track. Spa is 7 km, so 12 laps there take about as long as 15 elsewhere. A setting offers short, normal (15) and long (20).
- **Save during a race:** needed on a phone, because 23 minutes is a long time without a call or a bus stop.
- **Races per season:** 4, 4, 5, 5, 6, 6, 7, 7, 8, 8.
- **Tracks:** the PC game has six real circuits: Spa, Silverstone, Monza, Hungaroring, Zandvoort and Sepang. Later seasons need at least two more.

## Eras

These ten cars feel different enough to be worth a season each. Weights are the minimum for the year, with driver. The feel column is a design target, not a measurement.

| Season car | What is new | Weight (kg) | How it should feel |
|---|---|---|---|
| 2010 | V8, [double diffuser](https://www.skysports.com/f1/news/12538/6820283/changes-for-2011), no KERS, no DRS | [620](https://www.f1technical.net/news/28346) | Light and planted, simple, tyres that last |
| 2011 | [KERS 60 kW for 6.6 s a lap, DRS, Pirelli tyres](https://www.skysports.com/f1/news/12538/6820283/changes-for-2011) | 640 | Tyres fall apart, buttons to manage |
| 2013 | V8 with about [750 bhp](https://www.formula1.com/en/latest/article/a-racing-revolution-understanding-2014s-technical-regulations.1bTbN3OAEksY00PVE62KvC), the car in the game now | [642](https://www.formula1.com/en/latest/article/a-racing-revolution-understanding-2014s-technical-regulations.1bTbN3OAEksY00PVE62KvC) | Sharp, revs high, nervous on worn tyres |
| 2014 | [V6 turbo hybrid, 8 gears, 160 bhp electric for 33 s](https://www.formula1.com/en/latest/article/a-racing-revolution-understanding-2014s-technical-regulations.1bTbN3OAEksY00PVE62KvC) | 690 | Big low-end shove, rear slides out of corners |
| 2016 | The same rules, grown up | 702 | Very fast on straights, calmer rear |
| 2017 | [2 m wide, tyres about 25% wider](https://www.formula1.com/en/championship/inside-f1/rules-regs/2017-season-changes.html) | [728](https://www.f1technical.net/news/28346) | Huge grip, high cornering speed, harder to follow |
| 2020 | The most downforce, before the [10% cut for 2021](https://www.formula1.com/en/latest/article/tech-tuesday-what-exactly-are-the-revised-2021-aero-regs-and-will-they-shake.43LD6esoOR8JHy5gZOicYz) | about 746 | On rails until it lets go |
| 2022 | [Ground effect, 18-inch wheels](https://www.motorsportmagazine.com/articles/single-seaters/f1/from-turbo-bans-to-the-return-of-ground-effect-f1s-technical-regulation-timeline) | 798 | Heavy and lazy in slow corners, superb in fast ones, bounces |
| 2025 | Ground effect, refined | [800](https://www.formula1.com/en/latest/article/from-smaller-cars-to-a-bigger-budget-cap-12-rule-changes-you-need-to-know-about-in.56uUTFhB0z5j3iZfhC0rGP) | Stiff, precise, narrow window |
| 2026 | [Active wings, 350 kW electric, overtake mode](https://www.formula1.com/en/latest/article/from-smaller-cars-to-a-bigger-budget-cap-12-rule-changes-you-need-to-know-about-in.56uUTFhB0z5j3iZfhC0rGP) | 768 | Smaller and lighter, less grip, battery is the game |

## Handling

One physics model drives every era. Each car is a file of numbers, and each team is a small change on top of its era. The model already has about half of what is needed.

| Need | State | For which cars |
|---|---|---|
| Weight, size, weight balance, gears, engine revs | In the model | All |
| KERS and DRS | In the model | 2011, 2013 |
| Tyre grip, wear and heat, compounds | In the model, tuned for realism | All |
| Slipstream and dirty air | In the model | All |
| Damage that costs grip, power and downforce | In the model | All |
| Turbo torque curve and lag, hybrid battery with modes | To add | 2014 to 2026 |
| Tyre width and size as numbers | To add | 2017 onward |
| Floor downforce that depends on ride height, with bouncing | To add | 2022, 2025 |
| Wings that open and close on straights | To add, grows out of DRS | 2026 |
| Setup: wings, brake balance, differential, stiffness | To add as a short menu | All |

- **Feel comes first.** An arcade layer on top makes slides slower to start and easier to catch. It is the same for every era, so each car keeps its character.
- **Aids never change the car.** They only help with steering, braking and throttle.
- **Extra buttons stay few on a phone.** One boost button covers KERS, hybrid and overtake mode. DRS and active wings get one more, or run by themselves.

## Tyres and pit stops

Tyres carry the whole strategy, because there is no fuel to manage. The car keeps a fixed weight for the race.

| Tyre | Lasts about | Pace when new |
|---|---|---|
| Soft | 5 laps | Fastest |
| Medium | 8 laps | About 0.6 s a lap slower |
| Hard | 12 laps | About 1.2 s a lap slower |

These are starting values for a 15-lap race, and get tuned by playing. They should make one and two stops almost equally fast.

- **Wear you can feel:** grip fades slowly, then faster near the end, down to a fixed limit.
- **Heat you can feel:** sliding, wheelspin and locking overheat a tyre within seconds. Clean driving cools it over a few corners.
- **Your style counts:** practice measures how fast you use each tyre. The team plans its pit window from that.
- **Pit calls go both ways:** the team suggests a window and calls you in. You can ask to stop early, or stay out.
- **Era flavour:** 2010 tyres last long, 2011 tyres wear fastest.

### Noticeable, never cruel

The target is arcade pro: effects are exaggerated so you notice them, but capped so a casual player can always finish the race.

| Effect | You notice | Worst case | Way back |
|---|---|---|---|
| Overheated tyres | Car slides wider, tyre glows red on the display | About 15% less grip to start with | 10 to 15 seconds of clean driving |
| Worn tyres | Longer braking, lazier turn-in | About 20% less grip to start with, roughly 4 to 5 s a lap | A pit stop |
| Locked wheels | Smoke, and one tyre heats up | A short run wide | Release the brake |

- **Warning first:** colour, sound and the engineer tell you before the grip goes.
- **No sudden disasters:** no punctures from wear, and no spin caused by tyres alone while stability help is on.
- **Skill is a bonus:** managing tyres well gains a few seconds or saves a stop. Ignoring them costs places, not the race.
- **Tyre effect setting:** light, normal or full. Computer drivers use the same setting, so racing stays fair.

### Cold tyres

Cold tyres have less grip too, mostly for the first few corners after the start and after a pit stop. They begin about 15% down and reach full grip within half a lap.

- **Softs warm up fastest, hards slowest,** so a hard tyre costs more on its first lap.
- **Rain and slow driving cool tyres.** Weaving, braking and fast corners heat them.
- **The display shows blue, then normal, then red.**

### Weather and tyre heat

| Conditions | Warming up | Overheating | What it means |
|---|---|---|---|
| Hot and sunny | Fast | Easy | Softs fade early, hards work well |
| Cloudy | Normal | Normal | The balanced case |
| Night or cold | Slow | Rare | Softs work best, hards struggle |
| Damp | Slow | Slicks rarely, intermediates on dry patches | Slicks need care, intermediates are safe |
| Rain | Very slow for slicks | Only wets on a drying road | Slicks never get warm, wets and intermediates do |

### Degradation

Heat comes and goes, but wear is permanent until you pit. It builds in three stages.

| Stage | Share of tyre life | Grip lost | Feel |
|---|---|---|---|
| Fresh | First 60% | Up to 5% | Almost full pace |
| Fading | 60% to 100% | 5% to 12% | Longer braking, lazier turn-in |
| Gone | Up to two laps past its life | 12% to 20%, then no further | Sliding, the engineer calls you in |

- **Wears faster:** sliding, locked wheels, wheelspin, overheated tyres, hot days, and wets on a dry road.
- **Wears slower:** smooth steering, early lifting, clean exits.
- **Driving style moves it by one or two laps** on a medium, not by half a race.
- **Each tyre wears by itself.** A track with many right-handers works the left tyres hardest.

The limits are set by feel: if a casual driver can’t tell fresh tyres from worn ones within a corner or two, they go up.

### Driving aids

Aids stop a mistake from becoming a crash, but they don’t hide the tyres. With ABS and traction control on, a worn car still needs a longer stop, pulls away more slowly and runs wider.

- **Front and rear wear apart:** worn fronts push wide, worn rears struggle to put the power down. Both are felt with every aid on.
- **The aids show it too:** the ABS and traction lights flash more often as grip goes.

| Aid | Does | Available |
|---|---|---|
| ABS, traction, stability, steering help, corner braking | As now, each with its own strength | Every era |
| Auto DRS | Opens the wing when allowed, closes it for braking | 2011 to 2025 |
| Auto boost | Spends KERS or hybrid power where it gains most, keeps some to attack or defend | 2011 onward |
| Auto active wings and overtake mode | Switches wings on straights, uses overtake mode when close behind | 2026 |

Each automatic aid can be switched off for a small gain: good timing by hand beats it by a few tenths a lap.

## Random events and team development

An **Events** option switches car problems on or off for every car, not only yours. How often a car has trouble depends on how its team spends its development.

Each team has three hidden scores:

- **Resources:** how much it can develop in a season. Top teams have more.
- **Research quality:** how much it gets out of that work.
- **Focus:** the share that goes into speed, with the rest going into reliability.

These give two results, **speed** and **reliability**. A rich team that goes all in on speed can be the fastest and still break down often. A small team can be slow but dependable, though most small teams will have more trouble because they have less to spend. A new rules era lowers everyone’s reliability for its first season.

| Event | What happens | What you can do |
|---|---|---|
| Engine overheating | Power drops a little | Get out of the car ahead’s air, lift early for a lap |
| Hybrid or KERS fault | No boost for a few laps | Drive around it |
| Gearbox trouble | Slower gear changes | Carry on, or ease off |
| Brake overheating | Longer braking | Brake earlier, cool them |
| Slow pit stop | A few seconds lost | Nothing, it happens |
| Engine failure | Out of the race | Warning signs usually come first |

| Chance per car, per race | Dependable team | Average team | Fragile team |
|---|---|---|---|
| Small problem | 3% | 7% | 12% |
| Retirement | 1% | 3% | 6% |

At the average rate you would retire about twice in a 60-race career and have about four small problems. In a 20-car race, about one car has a small problem and one drops out every other race.

- **Judged fairly:** a breakdown that isn’t your fault doesn’t hurt your reputation or your team’s trust.
- **Hints, not numbers:** the scores stay hidden. News, the engineer and watching rivals retire tell you which teams are fragile, which matters when offers come.
- **Your say:** a trusted driver can ask the team to push for speed or reliability.

## Build order

Handling comes first, and each step is something to play.

1. **2013 car feels right:** arcade layer, aid presets, tyre heat and wear you notice.
2. **Three test cars:** 2010, 2014 and 2022, using the current car’s body. If these three feel clearly different, the model can hold all ten.
3. **One full weekend:** practice, qualifying and a 15-lap race against computer drivers, with pit stops.
4. **Race engineer:** pit windows, positions, damage and team orders, as text first and voice later.
5. **Career, short version:** three seasons, team offers, reputation and trust.
6. **The rest:** all ten cars with their own bodies, more tracks, lookalike team names and liveries.

Car bodies are the largest job in step 6. The game has 2013 models only, and each era needs at least one new shape.

## Open questions

- Which parts of GRID Autosport and Real Racing 3 should the game keep, and which should it avoid?
- Normal race length: 15 laps or 20?
- Should a crash or a bad race allow a restart or rewind, or must you live with it?
- Do other drivers also change teams and retire over the years?

## Sources

Rule changes and weights come from the pages linked in the era table. The 2016 weight is the [2015 figure](https://www.f1technical.net/news/28346). The 2020 weight is approximate, from memory. Lap times, play hours and tyre figures are estimates.
