# Strategos CPC: a card duel for the Amstrad CPC 6128

A card game for one player against the computer, on a standard **Amstrad CPC 6128** (128K, disk drive).
Two armies of heroes, soldiers, beasts, mages, buildings and gods face each other. 234 cards.

## Play

- **In the browser:** [yannisideris.github.io/strategos-cpc](https://yannisideris.github.io/strategos-cpc/). The page carries its own small CPC emulator. Click the screen, then press Space.
- **On a 6128 or in an emulator:** download [STRATEGO.DSK](https://yannisideris.github.io/strategos-cpc/STRATEGO.DSK), put it in drive A and type `RUN"STRATEGO"`. The game needs 128K.
  In RetroArch (Caprice32 core) press Scroll Lock first, so that the keys reach the game.

It has been tested in emulators, not yet on a real 6128.

![Leonidas strikes at Cleopatra](docs/img/battle.png)

| | |
|---|---|
| ![The opening hand](docs/img/opening.png) | ![Choosing a card](docs/img/hand.png) |

## How to play

**You lose when you have no heroes left**, on the field, in your hand or in the deck. The same goes for Strategos, your opponent.

Each turn you do one thing:

- **Place a card** from your hand, in the front line or in the rear. It can act from your next turn.
- **Attack** with a card on the field.
- **Change lines.** A fighter in the rear steps forward, or one in front falls back. He moves to an empty place or changes places with the card in his lane. Choose the card, then one of your own places instead of a foe.
- **Cast** the spell of a mage on the field.
- **Call a god** straight from your hand.
- **Draw** a card from the deck.

Your army is on the left, his is on the right. The orange symbols at the bottom right show the kinds of cards he holds. The stack in the last position shows how many cards remain in his deck. It disappears when the deck is empty.

### Reading a card

- **The number is its strength.** It changes with the battle: a leader or a hero of the same people makes a card stronger, and a weakened card is dealt with less.
- **The squares are its life.** A dot is life lost.
- **In a fight** each side rolls a die and adds its strength. The attacker adds 1 more. If he at least equals the defender, he hits for about half his strength.
- **What gods and spells do to strength and life stays** for as long as the card lives. Shields last until your next turn.
- **Archers, slingers and spells** use a twenty-sided die instead.
- **The front line protects the rear.** Shooters and flying beasts can strike past it.
- **White card:** chosen, targeted or struck. **White edge:** shielded. **Dark card:** stunned.

What a card does is written at the bottom of the screen when you choose it.

| Key | Action |
|---|---|
| Arrows / QAOP / joystick | choose |
| Space / fire | act |
| Esc / second fire button | back, or a new hand at the start (it costs one card) |
| S | sound on or off |

**WATCH** on the title screen lets the computer play both sides. Esc goes back to the title.

## How it is made

- **Screen:** Mode 1 (320×200, 4 colours: black, orange, white, lime), double-buffered.
- **Code:** C compiled with [z88dk](https://github.com/z88dk/z88dk) (zsdcc), with Z80 assembly for drawing, the keyboard and sound.
- **Cards:** `data/cards.csv`.
- **Build:** Python 3 and z88dk 2.4 for Windows in `tools/z88dk`, then `python tools/build.py`. Change `SHORT` at the top of the script to your own folder.
- **Tests:** `emu/` runs the same emulator from Node. `node emu/fuzz.js 1 2` plays two games with random keys.

Made with AI coding assistants.
