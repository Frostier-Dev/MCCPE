# <img width="32" height="32" alt="icon" src="https://github.com/user-attachments/assets/357965f6-c8a4-4337-80c8-ae58510a81b9" /> Minecraft: Portable CXX Engine

```text
Current Version: c0.12.1
Current Version Group: Classic 'c'
```

**MCCPE** is a lightweight C++ Minecraft engine, built specifically for portable devices. The main goal of this project is to focus on smooth core gameplay mechanics rather than replicating every feature of the full game.

---

<img width="256" height="192" alt="screenshot" src="https://github.com/user-attachments/assets/1ba8b5c5-f3fe-491e-aa7e-a8d0f5820b66" />

---

## ✨ Current Features

- **Flat World:** Clean and optimized flat terrain ready for exploration and building.
- **4 Distinct Block Types:** Includes 4 different types of blocks to build with.
- **Building System:** Functional block placing and breaking mechanics designed for handheld controls.
- **Music track and Sound Effects:** Now includes functional sounds!
- **Simple initial menu:** To select between Flat World, Default World (Blocked for now) and Exit the game.
- **Exporting and importing worlds:** Now, by the menu, you can export your worlds and import worlds from other players!
- **Sharing data:** Now you can take screenshots to show your builds to the world.

<img width="256" height="192" alt="screenshot-00" src="https://github.com/user-attachments/assets/06147d47-00bc-4cf7-bf6d-1af0fe60efa2" />
<img width="256" height="192" alt="screenshot-01" src="https://github.com/user-attachments/assets/3ee26110-9100-46f2-921b-fc38fc47df95" />

---

## 🎮 Game Manual

**How-To-Use**:
1. Place the game file inside your SD/Micro SD Card;
2. Insert the card into your flashcart or directly into the SD slot (on DSi);
3. Turn on your console and open the homebrew menu (DSi) or the standard menu (DS);
4. Start the game by tapping the cartridge icon in the menu (DS) or by finding the file in your homebrew menu and launching it (DSi);
5. *(Extra)* Press **Start** to close the game or return to the homebrew menu.

> **Tip:** Use the default bootstrap.

**How to capture moments**:
1. Pause the game and navigate until reach 'Screenshot';
2. Press A;

> **Done!** Now look at your image at your computer
> Exports in Bitmap (.bmp)

**Controls**:
- **A Button:** Jump; Select an option on a menu;
- **Y Button:** Crouch (toggle);
- **B Button:** Run (toggle);
- **L Trigger:** Break blocks;
- **R Trigger:** Place blocks;
- **D-Pad:** Move the player around the world; Move trought the menu;
- **Touch Screen:** Control the player's camera;
- **Start**: Pause the game and go back to the menu.

---

## 📂 Project Structure

```text
MCCPE/
├── audio/       # Sound effects and music assets
├── graphics/    # Textures and 3D assets
├── nitrofs/     # Filesystem assets bundled into the NDS ROM
└── source/      # Core C++ engine source code
```
