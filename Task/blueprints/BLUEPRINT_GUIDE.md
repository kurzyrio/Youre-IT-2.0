# You're IT! 2.0 — Visual Blueprint Pack (Hand-Drawing & AI-Enhancement Guide)

All **six (6)** required Visual Blueprint reference sheets for **You're IT! 2.0** have been generated from the actual game maps (`assets/maps/*.json`), pixel sprites (`assets/textures/**`), and live gameplay renders, then mathematically composited and centered into lossless `2200 × 1700` RGB24 landscape bond-paper pages (`11 × 8.5 in` @ 200 DPI) using **FFmpeg** (`format=rgb24` + Lanczos scaling + exact `(W-w)/2, (H-h)/2` overlay centering, verified via `probe.py`).

---

## Included Reference Files (`Task/blueprints/`)

| Sheet | File | Professor Requirement | Complete Content Included (Redraw on Bond Paper) |
| :---: | :--- | :--- | :--- |
| **1** | `01_game_storyboard.png` | **1. Game Storyboard** (`4 scenes`) | Exact FFmpeg-centered 2×2 panel grid: **(1)** Real **Starting Screen** (`Title Menu -> New Game -> Archetype & Difficulty`) + **Intro Beat 1** (Maya's rent flashback) -> CTO Mr. Hale hiring Alex at Nexus AI HQ; **(2)** Core Gameplay (Admin PC -> Drop Mat -> Rack C1 -> 7-Stage Pipeline); **(3)** Crisis & Challenge (Zero-Day Vex `-55%` breach, Malware skulls, `>83°C` overheat, breaker sparks); **(4)** Split **Win** (`CHIEF AI FOUNDER!`: Ch.5 Frontier AGI + Tier 4 Dream Home) vs. **Lose / Critical Failure States** (`ER Collapse / Car Hit`, `0% Firewall & >88°C Meltdown`, `$300+ Debt Freeze / $0 AFK Pay`). |
| **2** | `02_level_design_and_maps.png` | **2. Level Design and Map** (`2 level maps`) | Two top-down maps from real JSON data with all 8 Legend symbols (`S`, `!`, `$`, `Star`, `+`, `#`, `=`, `D`) explicitly placed on both maps: **Map 1** = Nexus & Maplewood District (`96×64` Exterior with all 12 buildings, 5 enterable `[D]` doors, 148 real exterior props/obstacles — trees, pines, hedges, fences, benches, fountain, streetlights, HVAC — 16 moving cars, 3 City Helpdesk outages `[!]`, pickups `[$]`, `[+]` ER bay, `[STAR]` goals); **Map 2** = AI Datacenter, NOC & CTO Suite (`32×22` Interior with all 5 `[D]` doors, overhead cable ladders, bookshelves/printer/booths/cooler obstacles `[#]`, racks C1–C3, drop mat, workbench, NOC PC, Mr. Hale & Bit the Cat); plus a **Directory of the Other 4 Enterable Interiors** (`Metro Clinic 16×12`, `ByteMart & Diner 14×12`, `Family Home 14×12`, `Volt & Fin Shop 14×12`). |
| **3** | `03_character_and_objects.png` | **3. Character and Objects** (`hero, enemies, items`) | 4 complete FFmpeg-centered quadrants covering **every character and object in the game**: **(1) Hero** (Alex 4-way turnaround + walk pose, 3 mood expressions, **4 equipable Personal Gear upgrades**, and all **6 playable archetypes**); **(2) Allies, Pedestrians & Wildlife** (5 Heart-Bond NPCs: Maya, Mr. Hale, Dr. Vance, Sam/Marcus, Bit the Cat + 5 Town Pedestrian variants + 4 Park Wildlife critters: Sparrow, Pond Koi, Monarch, Blue Butterfly); **(3) Enemies, Threats & Vehicles** (Zero-Day Vex 3 expressions, Malware/Cyan/Shield firewall nodes, Dust, Tripped Breaker, Rain/Storm & Heatwave weather hazards, and all **6 City Traffic Vehicles**); **(4) Every Other Game Object** (40 categorized sprites across Datacenter/Hardware, Home/Market/Street, Metro Clinic Medical/Utilities, and Dual Currencies/Pipeline Packets/Minigame Tools). |
| **4** | `04_user_interface_design.png` | **4. User Interface Design** (`5 screen mockups`) | 5 clean FFmpeg-centered UI mockups faithful to the live game: **(1) Start Screen** (Park, Gazebo, Koi Pond, Metro Clinic, floating Logo & Hearth Menu); **(2) Level/Chapter & Difficulty Select** (`Ch.1–5 Roadmap` with all 3 tabs `Campaign / Arch Mods / Bonds`, vector golden REP stars, `Launch Climax`, `Draft Mod`, `Dream Home`, `Close`, and Pre-Game Difficulty Tiers `Junior / Mid / Senior`); **(3) Pause Screen** (tightly centered 5-button Hearth modal); **(4) Victory Screen** (`Campaign Complete` Grand Finale + 4-Card Epilogue + Daily S-Rank Shift Settlement summary); **(5) Game Over / Critical Failure & Retry** (`0%` empty Firewall Integrity bar + all 4 failure/recovery cards + `Retry / Resume Shift` & `Main Menu`). |
| **5** | `05_game_flowchart.png` | **5. Game Flowchart** (`1 flowchart`) | Complete non-crossing flowchart with Process boxes, Gold Decision pills (`?`), Green **YOU WIN** terminal listing **all 3 win goals** (`Ch.5 Frontier AGI Launch`, `Tier 4 Mortgage-Free Dream Home`, `Endless Prestige Mastery`), Red **Failure/Setback** terminals listing **all 6 lose/fail states** (`ER Collapse/Car Hit`, `0% Firewall Breach`, `>88°C Meltdown/Breaker Trip`, `0% SLA & $300+ Debt Freeze`, `Climax Fail`, `0-Action $0 Pay / Late Rent / Burnout`), **explicit dashed Recovery Loop rails** back to `PLAY SHIFT`, and a clean orthogonal **`NEXT CH.` Promotion loop**. |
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
> Enhance the visual presentation, lighting, line clarity, and color polish of my original hand-drawn 4-panel game storyboard for "You're IT! 2.0". Strictly keep my exact 2x2 panel layout, Starting Screen + Maya Intro Beat 1 inset, character poses, speech bubbles, captions, and split Win/Lose final panel. Clean up paper shadows, sharpen the ink linework, and apply a clean studio storybook-comic illustration finish without changing or replacing my original design or text.

### Prompt for Sheet 2 — Level Design and Map
> Enhance the visual presentation of my original hand-drawn 2-map level design blueprint for "You're IT! 2.0" (Exterior Nexus & Maplewood District + Interior AI Datacenter + 4-Interior Directory). Strictly preserve my exact building placement, road grid, trees/fences/pond obstacles, room partitions, server racks, cable trays, all 8 legend marker positions (S, !, $, Star, +, #, =, D), and bottom legend. Clean up paper lighting, crisp up the architectural graph-paper grid, and render it as a clean, vibrant game-design blueprint map without altering my layout.

### Prompt for Sheet 3 — Character and Objects
> Enhance the visual presentation of my original hand-drawn Character and Objects sheet for "You're IT! 2.0" (Hero Alex + 6 archetypes + Personal Gear, Allies/Pedestrians/Park Wildlife, Enemy Zero-Day Vex + Weather/Faults + 6 Vehicles, and all categorized Datacenter/Home/Clinic/Collectible Objects). Strictly retain every character silhouette, expression, item arrangement, quadrant layout, and label from my sketch. Clean the paper background, sharpen the outlines, and apply cohesive vibrant 2D indie-game concept art shading without replacing my original drawings.

### Prompt for Sheet 4 — User Interface Design
> Enhance the visual presentation of my original hand-drawn 5-screen UI mockup blueprint for "You're IT! 2.0" (Start Menu, 3-Tab Chapter & Difficulty Select, Pause Modal, Campaign Complete Victory, and Critical Failure/Retry with 0% Firewall bar). Strictly keep my exact 5-screen arrangement, button names, panels, star ratings, bars, and text labels. Clean up paper shadows and polish the frames into crisp cozy-wooden pixel/indie game UI mockups while remaining 100% faithful to my original sketch.

### Prompt for Sheet 5 — Game Flowchart
> Enhance the visual presentation of my original hand-drawn Game Flowchart for "You're IT! 2.0". Strictly keep every single box, gold decision pill, arrow direction, YES/NO label, dashed recovery return rail, NEXT CH. loop, green Win box (3 victory goals), red Failure/Setback boxes (6 fail states), and Flowchart Key exactly as drawn in my sketch. Straighten and polish the shapes, typography, and color coding into a crisp presentation-grade game design flowchart diagram on a clean light background.

### Prompt for Sheet 6 — Game Screen Layout
> Enhance the visual presentation of my original hand-drawn labeled gameplay screen blueprint for "You're IT! 2.0". Strictly preserve the center AI Datacenter gameplay scene, every HUD element (Score, Lives/Vitals, Level/Mission, Bag, Quick-Dock), circled Player Alex, Platforms/Floor Zones, Obstacles, Pickups, unobstructed South Exit Door End Point, and all 12 numbered non-crossing callout leader lines and bottom rubric checklist. Clean up paper lighting and polish the artwork and callouts into a crisp annotated game-design diagram without moving or removing any labels.

---

## Part 3: Physical Submission Checklist

- [ ] All **6 original hand-drawn bond papers** completed cleanly by hand (with Name & Date).
- [ ] All **6 clear individual photos** captured before AI enhancement.
- [ ] All **6 AI-enhanced outputs** saved digitally based directly on your original sketches.
- [ ] All **6 original hand-drawn bond papers** arranged in order (`1 -> 6`) inside a clean folder/clearbook for physical submission (do NOT submit printed AI images in place of your original hand drawings!).
