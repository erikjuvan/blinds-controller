# SuperMini and CC1101 enclosure v1

The two-piece case fits the ESP32-C3 SuperMini, the CC1101, the wire leads and the end-mounted coil in the bench setup. The assembled case measures **80 × 28 × 23.8 mm**. Four internal snap tabs hold the lid. Its centred two-line inscription has **Žaluzije** recessed by 0.6 mm and **ESP32-C3 + CC1101 - USB, WiFi** recessed by 0.4 mm.

The vertical outside corners have a 3.4 mm radius. The exterior top and bottom perimeters have 0.8 mm chamfers, and the USB-C entrance has a 1 mm chamfer. The base floor and lid roof both meet their inside walls with a continuous 2.0 mm fillet. A **stepped lap joint** aligns the halves. The base's inner rim rises 0.65 mm into a matching lid recess with 0.25 mm lateral clearance along the taper and 0.15 mm clearance above the raised shoulder. The outer shoulders set the flush seam. The step is relieved around the four side latch stations, and the rear pry recess provides access for opening.

Two tabs on each long side use 10.40 mm wide hooks with 0.85 mm nominal engagement, 0.15 mm clearance above the release face, and a **15° release face measured from horizontal**. Each base pocket is **11.10 mm wide**, giving 0.35 mm clearance at each end. Each tab has a straight 1.50 mm stem and a 1.10 mm fillet where it joins the lid.

| File | Use |
| --- | --- |
| [base.stl](base.stl) | Slice with the floor on the bed |
| [lid.stl](lid.stl) | Slice with the lettered face on the bed |
| [enclosure.FCStd](enclosure.FCStd) | Opens with both PCBs seated in the base and the lid beside it. Toggle **Installed PCB references** in the model tree to inspect the empty base. Set the lid's Placement position to zero to see the assembled case. |
| [build_enclosure.py](build_enclosure.py) | Change dimensions and regenerate the CAD and print files |

## Fit and assembly

The enclosure was accepted as v1 for the current setup. The PCBs fit slightly tight, and the lid and base do not snap together cleanly.

- Each PCB rests on a single 9 mm wide platform, 6.8 mm above the bench. The flat top is 17.9 mm long for the SuperMini and 14.8 mm for the CC1101. Use optional thin, nonconductive double-sided tape up to 0.25 mm thick on the centre strip. Keep the tape clear of the pads and solder joints.
- The SuperMini stays at the USB-C opening and the CC1101 sits **5.0 mm** from the SuperMini PCB edge. The catch stems allow **0.40 mm** clearance from the measured PCB edges. The plain end stops have **0.10 mm** nominal clearance at the SuperMini and **0.06 mm** at the CC1101 substrate edge, allowing for the signal pads that project 0.05 mm in the STEP. The measured outlines are **22.7 × 17.8 mm** and **19.6 × 17.0 mm**, respectively. The original **22.8 × 18.0 mm** SuperMini STEP is centred on its measured outline. The board corners can overlap the neutral spring catches in FreeCAD. Clearance checks account for outward catch travel.
- Facing from USB-C toward the antenna, the SuperMini has a front-left catch through the first pin, a plain front-right side guide, a catch on each side spanning the last two pins, and two 4 mm catches at the rear beside the central component. The CC1101 has two catches on each long edge and two at the antenna end. The plain guides reach the same height as their board's catch heads, **9.23 mm** from the bench for the SuperMini and **8.82 mm** for the CC1101. Both CC1101 end stops are solid blocks across their **3.65 mm** width, with a top lead-in chamfer. Each catch has a 1.20 mm spring stem, a 1.75 mm root and a **2.00 mm** span from the nose to the back face. The 45° bearing face overlaps the PCB by **0.40 mm** and sits 0.03 mm above a centred bare PCB corner. The tip has a **0.19 mm** flat. All catches and positioning stops blend into the floor with 1.45 mm fillets. The tape platforms have 1.2 mm root fillets.
- The SuperMini has **14 mm** from the PCB top to the lid without tape. Route the wires above the catches in the shared gap and away from the lid snap tabs. Keep soldered leads out of the catch ramps. The case reserves a **20 mm × Ø8 mm** envelope for the coil and exposed lead beyond the CC1101.
- The USB-C opening measures **11.6 × 6.0 mm** through the wall and flares to **13.6 × 8.0 mm** at the entrance. The front stops sit clear of the cutout. The port centre remains approximately **8.9 mm** above the bench. USB-IF specifies the receptacle mating opening at a nominal **8.34 × 2.56 mm**. The case cutout is sized for cable access, and cable body dimensions vary. Check full insertion with the cable you plan to use. [USB-IF Type-C compliance document, §B.5](https://www.usb.org/sites/default/files/USB%20Type-C_Compliance%20Document_Rev_2_1b_June_2021.pdf#page=55)
- Put the boards in with the USB-C connector facing the opening and the coil facing the opposite wall. Press near the PCB edges so the posts spring over the boards. To remove a board, flex its post tips away from the PCB with a thin plastic tool while easing that edge upward.
- Test the empty lid fit first. Press over each long side until the four tabs engage. To open, insert a thin plastic spudger into the shallow antenna-end recess and twist gently to start lifting that end, then work along the sides. The recess stops short of the interior wall.

## Regeneration and checks

FreeCAD 1.1.3 and its Python interpreter generate the solid models and export both STL meshes in millimetres. From the repository root on Windows, run:

```powershell
& 'C:/Program Files/FreeCAD 1.1/bin/python.exe' enclosure/build_enclosure.py
```

Pass `--font PATH` for a different bold TrueType font with **Ž**. The supplied files use Arial Bold. The generator embeds both PCB references when the sources `external_models/esp32 c3 supermini.step` and `external_models/module-cc1101-1.snapshot.3/module_CC1101_t.step` are available. Pass `--verify-step` to check the boards with tape as well and export `external_models/cc1101-19.6mm.step`. It extends the 18.9 mm PCB substrate by 0.7 mm at the antenna end without moving the modeled pads or components. The CC1101 source STEP is a mechanical reference from a folder with 433 MHz imagery. The wire corridor and coil are checked with simplified clearance envelopes.

FreeCAD checks passed for USB-C access and the wire corridor and coil envelopes. The STEP solids cleared with 0.12 mm modeled outward head travel when seated bare and 0.37 mm with 0.25 mm tape. Both cleared seven sampled insertion positions at 0.62 mm outward head travel. These are geometric displacements. CAD checks verified the four widened pockets, hook engagement, and rear pry clearance with the hooks shifted to represent flex. Both exported meshes are watertight single components.
