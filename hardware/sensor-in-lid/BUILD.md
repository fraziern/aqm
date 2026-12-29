# Build steps: sensor in lid

## Buy

- **PETG filament, white**: Plain white, not clear or glitter-filled. The bar glows through a thin wall.
- **Stranded silicone wire, 28 AWG**: Six colors: red, black, yellow, blue, orange and white. About 30 cm of each. Solid wire is too stiff to fold into this case.
- **Resistor, 330 ohm, 1/4 W** (x1): Goes in the strip's data wire.
- **Diode, 1N4007** (x1): A 1N4001 works the same. It lowers the strip's supply a little, so the ESP32's 3.3 V signal suits it better.
- **Heat-shrink tubing, 2 mm and 3 mm**: The 3 mm size fits over the diode.
- **Polyimide (Kapton) tape**: Covers the bare solder joints on the boards.
- **Desoldering braid**: Only if your boards came with header pins soldered on.
- **Glue for the ESP32: 5-minute epoxy, or hot glue**: Epoxy is permanent. Hot glue can be pried off later, but may soften if the board runs hot. Don't use silicone or super glue, since their vapors can upset the gas sensor.
- **Electronics solder**
- **USB-C cable and 5 V phone charger** (x1): The cable must carry data, to load the program.
- **Aluminum foil tape or matte black paint**: Optional. Only if light leaks through the white walls.
- **M3 x 8 mm screws** (x6): 2 for the clamp plate, 4 for the base

## Tools

- Soldering iron
- Wire strippers and flush cutters
- Safety glasses
- Multimeter
- Phillips screwdriver for M3 screws
- Computer, to load the program

## Before you print

**Measure your four boards**

- Do this before you print.
- Check the width, height and thickness of the screen, ESP32 and light strip, and the light strip's LEDs. They should be about 7 mm apart from center to center, and their middles about 3 mm from one long edge. Its tray takes about 0.5 mm extra all round.
- Check the sensor board too. It lies on its side, with its pins in an upright row. There is room for a board up to 11.5 mm wide and 14 mm long, measured along the pins and away from them, and 1 to 1.7 mm thick. Parts on its back should stand no more than about 1 mm tall, and clear of its two short edges.
- If yours differ from the sizes in the Editor's Parts list, change them there first.

## Steps

### 1. Remove the header pins

- Skip this for any board that came without pins.
- Wear eye protection, since cut pins fly.
- Slide or snip off the black plastic strip first. Then heat each pin and pull it out, one at a time.
- Clear the holes with desoldering braid. Don't force a pin, or the pad can lift.
- If one won't come out, snip it to 2 mm or less on both sides.

### 2. Solder wires to the ESP32

- Cut two wires each of red, black, yellow and blue, and one orange, about 15 cm long. Strip 2 mm off the ends.
- Put both reds in 3V3, both yellows in GPIO 4 and both blues in GPIO 5. Orange goes in GPIO 6.
- There is one GND hole, so join both blacks and a third one, for the strip, to one short black wire. Solder that to GND and cover the joint.
- Solder the diode to a short wire from 5V, with its stripe away from the board. Solder the white wire to the stripe end. Cover the whole diode with heat-shrink.
- Only the white wire may go to 5V. Go by the names printed on your board.
- The board's plain side gets glued into the lid, so bring every wire out on the side with the chips. Solder on the plain side, and trim there to 2 mm or less. Those joints sit in the two grooves of its well.

### 3. Wire the light strip

- Use the end marked DIN or IN, not DOUT. If only arrows are printed, they point away from the DIN end.
- Solder white to 5V (or VCC), and black to GND.
- Solder the 330 ohm resistor into the orange wire, a little way from the strip, and cover it with heat-shrink. Then solder orange to DIN.
- Keep the solder low, and run the wires off the back, not over the LEDs.

### 4. Solder the screen

- Bring one red, black, yellow and blue wire in from the back of the board, the side without the glass.
- Red to VCC, black to GND, yellow to SDA, blue to SCL. The order differs between boards, so match the names, not the picture.
- Trim the joints to 2 mm or less, and flush on the glass side.
- Bend the wires flat, then cover the joints with tape.

### 5. Solder the sensor

- Do this away from the lid. The joints slide into its wall later, through an open slot.
- Solder the other red, black, yellow and blue wires to the back of the sensor board: red to VCC (or VIN), black to GND, yellow to SDA, blue to SCL.
- Trim the joints to 2 mm or less. Keep flux, solder smoke and fingers off the metal sensor, and never wash it with alcohol.

### 6. Test it before you close it

- Do this with all the boards spread out on a dry, non-metal surface.
- Before any power, use the multimeter to check that 3V3 and 5V don't beep against GND.
- Plug the ESP32 into your computer and load the program, with SDA on 4, SCL on 5 and the strip's data on 6. It also needs the Adafruit NeoPixel library.
- The screen should light up. If not, unplug it and check each wire's name at both ends.
- The bar stays dark while it warms up, then fills from the DIN end. All eight blinking red means the sensor isn't answering.
- Unplug it, then cover every bare joint with tape or heat-shrink.

### 7. Lay the screen in the shell

- Turn the shell upside down on a soft cloth, front face toward you.
- Peel off the screen's film.
- Lay it glass down between the corner walls, with its wires toward the back.

### 8. Screw the clamp in

- Slip it past the wires, with its open side toward them.
- The four pads rest on the screen board. Check that no wire is under a pad.
- Turn both screws in by hand, a little at a time. Stop as soon as the plate is snug, since the glass can crack.

### 9. Slide the light strip in

- LEDs toward the front wall, so each faces its own cell.
- The LEDs sit nearer one long edge. That edge goes in first, so the LEDs are uppermost in the finished monitor. That puts the end marked IN on the left as you look at the front of the finished monitor. With the shell upside down and its front toward you, that is on your right.
- Tilt the strip to match the sloped front, then slide it down along the slope until its edge sits under the lip. Don't press on the thin front.

### 10. Glue the ESP32 into its well

- Load the program and finish the test first, since this may be permanent. Keep the sensor in another room until the glue has set and the smell has gone.
- Try the board dry. Its plain side goes down onto the raised floor, chips and buttons facing you, with the USB socket resting in the slot at the back.
- Put two pea-sized dabs on the raised floor, one in the middle and one toward the screen. Keep the glue away from the USB socket, and out of the grooves beside the floor.
- Press the board in and hold it level until the glue grips. Wipe off any that squeezes up near the buttons or the socket.
- Lead the wires out over the low wall, toward the screen.

### 11. Slide the sensor into the lid

- Wait until the ESP32's glue has set and its smell has gone.
- The board stands on its side in two grooves in the lid, just inside the louvres on the left (on your right with the lid upside down and its front toward you). Its row of joints goes toward the light strip, and its metal sensor faces the louvres.
- Hold the board by its edges. Line up the joints with the open slot in the wall, and slide the board down until it stops. Two narrow ledges behind its short edges keep the rest of its back about 1 mm off the wall. The wires come out through the slot, on the side toward the ESP32.
- It should slide with light pressure. If it's tight, scrape the grooves lightly instead of forcing it. Nothing else holds it until the base is on, so keep the lid upside down.
- Keep glue and fingers off the metal sensor.

### 12. Close the base

- Lay the diode, resistor and spare wire flat on the base under the screen. There is about 4 mm of height under the clamp, and less than 3 mm under its two screws, so don't stack them or run them under the screws.
- Keep wires clear of the four screw posts, the screws and the post on the base that comes up under the USB socket.
- Lower the base onto the upturned shell. Its post goes into the slot at the USB socket, the strip's edge into the groove at the front, and the two fingers behind the strip.
- Look through the two pinholes: each should show a button. Check that the one by the word BOOT is marked BOOT on your board.
- Check that no strip wire is under the strip's edge.
- It should close without force. If it doesn't, open it and move the wire.

### 13. Screw the base on

- Start all four screws before you tighten any.
- They cut their own threads, so stop when they're snug.
- Plug it in and check it once more. If light leaks beside the bar, line the outside of the light frame with foil tape or black paint. Keep foil off all metal contacts.

### 14. Set it on the table

- Place it near where you work, away from resin and alcohol splashes. The screen faces up, so don't let anything drip on it.
- Keep the louvres on the left and right clear.
- It learns your room's normal air, so leave it running, and start it in clean air.
- To store that clean air as its reference, tip it up and hold BOOT for 2 seconds with a paperclip through the pinhole marked BOOT underneath. The one beside it is RESET.
- The bar fills as VOCs rise: green near usual, amber when raised, red when high. Green does not mean safe. Keep your ventilation, gloves and respirator, whatever it reads.
