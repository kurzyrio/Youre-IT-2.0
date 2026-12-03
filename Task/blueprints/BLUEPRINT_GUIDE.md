# You're IT! 2.0 — Visual Blueprint Pack (Hand-Drawing & AI-Enhancement Guide)

All **six (6)** required Visual Blueprint reference sheets for **You're IT! 2.0** have been generated from the actual game maps (`assets/maps/*.json`), pixel sprites (`assets/textures/**`), and live gameplay renders, then mathematically composited and centered into lossless `2200 × 1700` RGB24 landscape bond-paper pages (`11 × 8.5 in` @ 200 DPI) using **FFmpeg** (`format=rgb24` + Lanczos scaling + exact `(W-w)/2, (H-h)/2` overlay centering, verified via `probe.py`).

---

## Included Reference Files (`Task/blueprints/`)

| Sheet | File | Professor Requirement | Complete Content Included (Redraw on Bond Paper) |
| :---: | :--- | :--- | :--- |
| **1** | `01_game_storyboard.png` | **1. Game Storyboard** (`4 scenes`) | Easy-to-hand-draw 2D cartoon 2×2 panel grid (simple circles, rectangles & speech bubbles — no hard shading!): **(1)** Wireframe **Starting Screen** (`YOU'RE IT! 2.0` menu + koi pond doodle) -> Maya, Alex & Mr. Hale outside Home & Nexus AI HQ; **(2)** Core Gameplay (Admin PC -> Drop Mat -> Alex carrying GPU crate -> Rack C1, Cooling Fan & Bit the Cat); **(3)** Crisis & Challenge (3×3 Firewall Grid + panicked Alex, Zero-Day Vex hacker box, `83°C HOT!` rack & sparking PSU Breaker); **(4)** Split **Win** (`CHIEF AI FOUNDER!`: cheering Alex & Maya + Star Trophy + Dream Home & Nexus AGI HQ) vs. **Lose / Critical Failure** (Dizzy Alex, Clinic ER bed, Dr. Vance + 3 failure cards). |
| **2** | `02_level_design_and_maps.png` | **2. Level Design and Map** (`all 6 maps & rooms`) | All **6 real maps & enterable rooms** drawn visually from `neighborhood.json` & `interiors.json`: **Top Row** = **Map 1** (`96×64` Exterior City with 12 buildings, 148 real props, 5 `[D]` doors, traffic & outages) + **Map 2** (`32×22` AI Datacenter, NOC, CTO Suite & Breakroom); **Middle Row** = **Map 3** (`Metro Urgent Care Clinic 16×12`), **Map 4** (`ByteMart & 24h Diner 14×12`), **Map 5** (`Family Home 14×12`), and **Map 6** (`Volt & Fin Hardware Shop 14×12`) with all furniture, NPCs & doors; **Bottom Row** = full-width 8-symbol Legend (`S`, `!`, `$`, `Star`, `+`, `#`, `=`, `D`). |
| **3** | `03_character_and_objects.png` | **3. Character and Objects** (`hero, enemies, items`) | 4 complete FFmpeg-centered quadrants covering **every character and object in the game**: **(1) Hero** (Alex 4-way turnaround + walk pose, 3 mood expressions, **4 equipable Personal Gear upgrades**, and all **6 playable archetypes**); **(2) Allies, Pedestrians & Wildlife** (5 Heart-Bond NPCs: Maya, Mr. Hale, Dr. Vance, Sam/Marcus, Bit the Cat + 5 Town Pedestrian variants + 4 Park Wildlife critters: Sparrow, Pond Koi, Monarch, Blue Butterfly); **(3) Enemies, Threats & Vehicles** (Zero-Day Vex 3 expressions, Malware/Cyan/Shield firewall nodes, Dust, Tripped Breaker, Rain/Storm & Heatwave weather hazards, and all **6 City Traffic Vehicles**); **(4) Every Other Game Object** (40 categorized sprites across Datacenter/Hardware, Home/Market/Street, Metro Clinic Medical/Utilities, and Dual Currencies/Pipeline Packets/Minigame Tools). |
| **4** | `04_user_interface_design.png` | **4. User Interface Design** (`5 screen mockups`) | 5 clean FFmpeg-centered UI mockups faithful to the live game: **(1) Start Screen** (Park, Gazebo, Koi Pond, Metro Clinic, floating Logo & Hearth Menu); **(2) Level/Chapter & Difficulty Select** (`Ch.1–5 Roadmap` with all 3 tabs `Campaign / Arch Mods / Bonds`, vector golden REP stars, `Launch Climax`, `Draft Mod`, `Dream Home`, `Close`, and Pre-Game Difficulty Tiers `Junior / Mid / Senior`); **(3) Pause Screen** (tightly centered 5-button Hearth modal); **(4) Victory Screen** (`Campaign Complete` Grand Finale + 4-Card Epilogue + Daily S-Rank Shift Settlement summary); **(5) Game Over / Critical Failure & Retry** (`0%` empty Firewall Integrity bar + all 4 failure/recovery cards + `Retry / Resume Shift` & `Main Menu`). |
| **5** | `05_game_flowchart.png` | **5. Game Flowchart** (`1 IT flowchart`) | Standard **ISO 5807 / ANSI IT Flowchart** using proper symbols: **Oval Terminators** (`START` & `END: YOU WIN!`), **Parallelogram I/O** (`INPUT: SETUP & STORY`), **Sharp-Corner Rectangles** (`PLAY SHIFT`, `CH.1-4 PROMOTION`, `FAIL 1–3`), **Double-Bar Predefined Process** (`FIX / DEFEND` 7 minigames subroutine), and **5 True 4-Point Decision Diamonds (`<>`)**, plus **all 3 win goals**, **all 6 lose/fail states**, explicit dashed recovery rails, blue `NEXT CH.` loop, and a visual **ISO 5807 Symbol Key**. |
| **6** | `06_game_screen_layout.png` | **6. Game Screen Layout** (`1 labeled gameplay screen`) | Centered real `1920×1080` AI Datacenter gameplay screen (`qa_04_datacenter_expanded_32x22.png`) with 12 zero-crossing ruler callouts explicitly covering **all 8 professor rubric items**: **Score** (`#1`), **Lives/Vitals** (`#8`), **Level** (`#1 & #2`), **Player Alex** (`#10`, circled cleanly), **Platforms / Floor Zones** (`#4`), **Obstacles** (`#11`: Walls, Glass & Colliders), **Pickups** (`#5` Drop Mat Crates & `#6` 5-Slot Bag), and **End Point** (`#12`: unobstructed South Exit Door `[^]` portal to City Map), plus a bottom verification checklist. |
| **PDF** | `Youre_IT_2_Visual_Blueprints.pdf` | All 6 sheets compiled | Printable 6-page Landscape Letter (`11 × 8.5 in`) reference booklet. |

---

## Part 1: Quick Tips for Hand-Drawing on Clean Bond Paper

1. **Use 6 separate clean Short Bond Papers** in **Landscape** orientation (`11 × 8.5 in`).
2. **Draw the outer double border & top header first** with a ruler and black pen (`Task #`, `Title`, `GAME: YOU'RE IT! 2.0`, plus `Name` & `Date` at the bottom right).
3. **Sketch lightly in pencil first**, check that all labels fit cleanly without crowding, then **trace over outlines with a black fine-liner/sign pen** and add light colored-pencil highlights (Green = Start/Win, Red = Enemies/Hazards, Yellow/Gold = Decisions/Pickups, Blue/Teal = Infrastructure).
4. **Use a ruler** for Sheet 2 (maps/roads/walls), Sheet 4 (UI boxes), Sheet 5 (flowchart boxes, 90° arrows & dashed return rails), and Sheet 6 (gameplay rectangle & non-crossing callout lines).

---

## Part 2: Copy-Paste AI Enhancement Prompts (After Taking Photos of Your 6 Hand Drawings)

Take a well-lit, flat, overhead photo of each of your **original hand-drawn bond papers**, upload each photo individually to your chosen AI image tool, and use the matching prompt below so the AI **enhances presentation while strictly preserving your original hand-drawn layout, concept, and labels**:

### Prompt for Sheet 1 — Game Storyboard
> Enhance the visual presentation, lighting, line clarity, and color polish of my original hand-drawn 4-panel cartoon game storyboard for "You're IT! 2.0". Strictly keep my exact 2x2 panel layout, Starting Screen wireframe, simple cartoon characters (Maya, Alex, Mr. Hale, Bit the Cat, Zero-Day Vex, Dr. Vance), speech bubbles, captions, and split Win/Lose final panel. Clean up paper shadows, sharpen the ink linework, and apply a clean studio 2D cartoon illustration finish without changing or replacing my original design or text.

### Prompt for Sheet 2 — Level Design and Map
> Enhance the visual presentation of my original hand-drawn 6-map level design blueprint for "You're IT! 2.0" (Map 1 Exterior City, Map 2 AI Datacenter, Map 3 Metro Clinic, Map 4 ByteMart & Diner, Map 5 Family Home, and Map 6 Volt & Fin Hardware Shop). Strictly preserve my exact building placement, road grid, trees/fences/pond obstacles, interior room layouts, furniture stations, all 8 legend marker positions (S, !, $, Star, +, #, =, D), and bottom legend. Clean up paper lighting, crisp up the architectural graph-paper grid, and render it as a clean, vibrant game-design blueprint map without altering my layout.

### Prompt for Sheet 3 — Character and Objects
> Enhance the visual presentation of my original hand-drawn Character and Objects sheet for "You're IT! 2.0" (Hero Alex + 6 archetypes + Personal Gear, Allies/Pedestrians/Park Wildlife, Enemy Zero-Day Vex + Weather/Faults + 6 Vehicles, and all categorized Datacenter/Home/Clinic/Collectible Objects). Strictly retain every character silhouette, expression, item arrangement, quadrant layout, and label from my sketch. Clean the paper background, sharpen the outlines, and apply cohesive vibrant 2D indie-game concept art shading without replacing my original drawings.

### Prompt for Sheet 4 — User Interface Design
> Enhance the visual presentation of my original hand-drawn 5-screen UI mockup blueprint for "You're IT! 2.0" (Start Menu, 3-Tab Chapter & Difficulty Select, Pause Modal, Campaign Complete Victory, and Critical Failure/Retry with 0% Firewall bar). Strictly keep my exact 5-screen arrangement, button names, panels, star ratings, bars, and text labels. Clean up paper shadows and polish the frames into crisp cozy-wooden pixel/indie game UI mockups while remaining 100% faithful to my original sketch.

### Prompt for Sheet 5 — Game Flowchart
> Enhance the visual presentation of my original hand-drawn ISO 5807 IT Game Flowchart for "You're IT! 2.0". Strictly keep every standard IT flowchart shape (oval Start/End terminators, parallelogram I/O, sharp-corner process rectangles, double-bar predefined process box, 4-point decision diamonds), arrow direction, YES/NO label, dashed recovery return rail, NEXT CH. loop, green Win terminator, orange Failure boxes, and ISO 5807 Symbol Key exactly as drawn in my sketch. Straighten and polish the shapes, typography, and color coding into a crisp presentation-grade IT game flowchart diagram on a clean light background.

### Prompt for Sheet 6 — Game Screen Layout
> Enhance the visual presentation of my original hand-drawn labeled gameplay screen blueprint for "You're IT! 2.0". Strictly preserve the center AI Datacenter gameplay scene, every HUD element (Score, Lives/Vitals, Level/Mission, Bag, Quick-Dock), circled Player Alex, Platforms/Floor Zones, Obstacles, Pickups, unobstructed South Exit Door End Point, and all 12 numbered non-crossing callout leader lines and bottom rubric checklist. Clean up paper lighting and polish the artwork and callouts into a crisp annotated game-design diagram without moving or removing any labels.

---

## Part 3: Physical Submission Checklist

- [ ] All **6 original hand-drawn bond papers** completed cleanly by hand (with Name & Date).
- [ ] All **6 clear individual photos** captured before AI enhancement.
- [ ] All **6 AI-enhanced outputs** saved digitally based directly on your original sketches.
- [ ] All **6 original hand-drawn bond papers** arranged in order (`1 -> 6`) inside a clean folder/clearbook for physical submission (do NOT submit printed AI images in place of your original hand drawings!).
